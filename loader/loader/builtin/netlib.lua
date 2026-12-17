-- netlib: ModLoader'in yerlesik ag kutuphanesi (UDP uzerinde).  Kullanim: local net = require("netlib")
--
--   net.start{ port=7777, name="Player", peer="192.168.43.1" }   -- peer verilmezse yayin (broadcast) ile esleri bulur
--   net.on("tur", function(from, veri) ... end)                  -- 'tur' tipindeki mesajlari al (from = es tablosu)
--   net.send("tur", veri)                                         -- tum eslere, kayip olabilir (hizli durum verisi icin)
--   net.send_reliable("tur", veri)                                -- ulasana kadar tekrar gonderilir (bitis, sohbet vb.)
--   net.tick(dt)                                                  -- her karede cagir (mod on_update icinde)
--   net.peers  -> { ["ip:port"] = {ip=, port=, name=, rtt=, last=, id=} }
--   net.count() -> canli es sayisi        net.me -> kendi bilgim (id, name)
-- Veri: string. (Sayi/tablo gondermek icin net.pack / net.unpack kullan.)
-- Protokol satiri:  ML1|<tur>|<seq>|<kaynakid>|<veri>   seq=0 -> guvenilmez; seq>0 -> onay (ACK) beklenir.

local M = {}
M.peers = {}
M.me = { id = 0, name = "?" }

local handlers = {}
local DEFAULTS = { port = 7777, name = "Player", peer = nil, timeout = 5, hello_every = 1.0, ping_every = 1.0, passive = false }
local cfg = {}
for k, v in pairs(DEFAULTS) do cfg[k] = v end
local clock, started = 0, false
local seq_out = 0
local pending = {}           -- seq -> {pkt=, ip=, port=, tries=, next=}
local seen = {}              -- tekrar eden guvenilir mesajlari ele:  "id:seq" -> zaman
local t_hello, t_ping = 0, 0
local ips_cache = nil
local io_ = il2cpp           -- net_open/net_send/net_recv burada
M.stats = { tx = 0, rx = 0 }  -- Lua tarafi sayaclari (loader v0.11'de io_.net_info() ile arayuz bazli sayaclar da var)
M.last_error = nil
local rxlog = 0

local function rand_id()
  math.randomseed(math.floor((os.clock() * 1e6) % 2147483647) + (os.time() % 100000))
  return math.random(1, 2147483000)
end

-- ---- basit veri paketleme: {a=1,b="x"} <-> "a=1;b=x" (alan basina; ; | = icermemeli) ----
function M.pack(t)
  local out = {}
  for k, v in pairs(t) do out[#out + 1] = tostring(k) .. "=" .. tostring(v) end
  return table.concat(out, ";")
end
function M.unpack(s)
  local t = {}
  for k, v in tostring(s):gmatch("([^;=]+)=([^;]*)") do t[k] = tonumber(v) or v end
  return t
end

local broadcast_targets_ref
local function raw_send(ip, port, tur, seq, data)
  local pkt = table.concat({ "ML1", tur, tostring(seq), tostring(M.me.id), data or "" }, "|")
  local ok, e = io_.net_send(ip, port, pkt)
  if ok then M.stats.tx = M.stats.tx + 1 elseif e then M.last_error = tostring(e) end
  return pkt
end

function M.on(tur, fn)
  local previous = handlers[tur]
  handlers[tur] = fn
  return previous
end

local function key(ip, port) return ip .. ":" .. tostring(port) end

local function get_peer(ip, port, id, name, ifn)
  local k = key(ip, port)
  local p = M.peers[k]
  if not p then
    p = { ip = ip, port = port, id = id, name = name or "?", rtt = 0, last = clock, joined = clock }
    M.peers[k] = p
    if handlers["_join"] then pcall(handlers["_join"], p) end
  end
  p.last = clock
  if ifn and ifn ~= "*" then p.iface = ifn end
  if id then p.id = id end
  if name and name ~= "" then p.name = name end
  return p
end

function M.count()
  local n = 0
  for _, p in pairs(M.peers) do if clock - p.last < cfg.timeout then n = n + 1 end end
  return n
end

local function each_live(fn)
  for _, p in pairs(M.peers) do if clock - p.last < cfg.timeout then fn(p) end end
end

function M.send(tur, data)
  each_live(function(p) raw_send(p.ip, p.port, tur, 0, data) end)
end

-- belirli bir ese (p = net.peers icindeki kayit)
function M.send_to(p, tur, data) raw_send(p.ip, p.port, tur, 0, data) end

function M.send_reliable_to(p, tur, data)
  seq_out = seq_out + 1
  local pkt = raw_send(p.ip, p.port, tur, seq_out, data)
  pending[seq_out .. ":" .. key(p.ip, p.port)] = { pkt = pkt, ip = p.ip, port = p.port, tries = 1, next = clock + 0.15, seq = seq_out }
end

-- yerel agdaki herkese (tur, veri) yayini
function M.broadcast(tur, data)
  for _, ip in ipairs(broadcast_targets_ref()) do raw_send(ip, cfg.port, tur, 0, data) end
end

function M.alive(p) return p and (clock - p.last) < cfg.timeout end
function M.now() return clock end

-- loader v0.11 ag bilgisi (arayuz soketleri, sayaclar); eski loader'da nil
function M.info()
  if not io_.net_info then return nil end
  local ok, i = pcall(io_.net_info)
  if ok then return i end
end

function M.send_reliable(tur, data)
  each_live(function(p)
    seq_out = seq_out + 1
    local pkt = raw_send(p.ip, p.port, tur, seq_out, data)
    pending[seq_out .. ":" .. key(p.ip, p.port)] = { pkt = pkt, ip = p.ip, port = p.port, tries = 1, next = clock + 0.15, seq = seq_out }
  end)
end

local function broadcast_targets()
  local t = { "255.255.255.255" }
  -- loader v0.11+: 255.255.255.255 her arayuzden (sinirli + alt ag yayini) kendisi gonderilir; tahmini .255 listesi gerekmez
  if io_.net_info then return t end
  if not ips_cache then
    ips_cache = {}
    local ok, list = pcall(io_.net_ips)
    if ok and list then
      for _, s in ipairs(list) do
        local a, b, c = s:match("^(%d+)%.(%d+)%.(%d+)%.%d+")
        if a then ips_cache[#ips_cache + 1] = a .. "." .. b .. "." .. c .. ".255" end
      end
    end
  end
  for _, x in ipairs(ips_cache) do t[#t + 1] = x end
  return t
end

broadcast_targets_ref = broadcast_targets

function M.start(c)
  for k, v in pairs(DEFAULTS) do cfg[k] = v end
  for k, v in pairs(c or {}) do cfg[k] = v end
  M.peers = {}; pending = {}; seen = {}; t_hello = -99; t_ping = 0; ips_cache = nil
  M.me.id = rand_id()
  M.me.name = cfg.name
  local ok, err = io_.net_open(cfg.port)
  if not ok then M.last_error = tostring(err); log("netlib: could not open socket: " .. tostring(err)); return false end
  M.last_error = nil
  M.stats.tx, M.stats.rx = 0, 0; rxlog = 0
  started = true
  return true
end

-- ayriliyorum: eslere haber ver, listeyi temizle (soket acik kalir)
function M.bye()
  for _ = 1, 3 do each_live(function(p) raw_send(p.ip, p.port, "_bye", 0, "") end) end   -- guvenilir degil: 3 kopya
  M.peers = {}; pending = {}
end

function M.stop()
  M.bye()
  started = false
  pcall(io_.net_close)
end

local function handle(data, ip, port, ifn)
  local tur, seq, id, body = data:match("^ML1|([^|]*)|(%d+)|(%d+)|?(.*)$")
  if not tur then return end
  id = tonumber(id); seq = tonumber(seq)
  if id == M.me.id then return end                      -- kendi yayinimiz
  M.stats.rx = M.stats.rx + 1
  if rxlog < 8 then
    rxlog = rxlog + 1
    log(string.format("netlib: received packet #%d type=%s source=%s:%s interface=%s", rxlog, tur, ip, tostring(port), tostring(ifn or "?")))
  end
  local p = get_peer(ip, port, id, nil, ifn)
  if tur == "_bye" then
    M.peers[key(ip, port)] = nil
    if handlers["_leave"] then pcall(handlers["_leave"], p) end
    return
  end
  if tur == "_ack" then
    pending[tostring(tonumber(body)) .. ":" .. key(ip, port)] = nil
    return
  end
  if seq > 0 then                                       -- guvenilir: onayla, tekrari isleme
    raw_send(ip, port, "_ack", 0, tostring(seq))
    local sk = id .. ":" .. seq
    if seen[sk] then return end
    seen[sk] = clock
  end
  if tur == "_hello" then
    p.name = body ~= "" and body or p.name
    raw_send(ip, port, "_hi", 0, M.me.name)
    return
  elseif tur == "_hi" then
    p.name = body ~= "" and body or p.name
    p.hi = true                      -- bizim _hello'muza cevap veren es (kurucu)
    return
  elseif tur == "_ping" then
    raw_send(ip, port, "_pong", 0, body)
    return
  elseif tur == "_pong" then
    local t0 = tonumber(body)
    if t0 then p.rtt = (clock - t0) end
    return
  end
  local h = handlers[tur]
  if h then pcall(h, p, body) end
end

function M.tick(dt)
  if not started then return end
  clock = clock + dt
  for _ = 1, 40 do
    local d, ip, port, ifn = io_.net_recv()
    if not d then break end
    handle(d, ip, port, ifn)
  end
  -- es kesfi
  if not cfg.passive and clock - t_hello >= cfg.hello_every and (cfg.peer or M.count() == 0) then
    if cfg.peer then
      -- hedef IP'den canli bir es yoksa selam gondermeyi surdur (baska kaynaklardan gelen paketler engellemesin)
      -- cfg.peer bir IP ya da IP listesi olabilir (kisa kod birden cok agda denenir)
      local targets = type(cfg.peer) == "table" and cfg.peer or { cfg.peer }
      local have = false
      for _, p in pairs(M.peers) do
        for _, ip in ipairs(targets) do
          if p.ip == ip and clock - p.last < cfg.timeout then have = true end
        end
      end
      if not have then
        t_hello = clock
        for _, ip in ipairs(targets) do raw_send(ip, cfg.port, "_hello", 0, M.me.name) end
      end
    else
      t_hello = clock
      for _, ip in ipairs(broadcast_targets()) do raw_send(ip, cfg.port, "_hello", 0, M.me.name) end
    end
  end
  -- ping
  if clock - t_ping >= cfg.ping_every then
    t_ping = clock
    each_live(function(p) raw_send(p.ip, p.port, "_ping", 0, string.format("%.3f", clock)) end)
  end
  -- guvenilir mesaj tekrari
  for k, e in pairs(pending) do
    if clock >= e.next then
      if e.tries >= 20 or clock - (M.peers[key(e.ip, e.port)] or {last = -99}).last > cfg.timeout then
        pending[k] = nil
      else
        e.tries = e.tries + 1
        e.next = clock + 0.15 * math.min(e.tries, 6)
        io_.net_send(e.ip, e.port, e.pkt)
      end
    end
  end
  -- cok eski eslerin kaydini sil
  if (clock % 5) < dt then
    for k, p in pairs(M.peers) do if clock - p.last > 30 then M.peers[k] = nil end end
  end
  -- eski 'seen' kayitlari
  if (clock % 10) < dt then
    for k, t in pairs(seen) do if clock - t > 30 then seen[k] = nil end end
  end
end

package.loaded["netlib"] = M
return M
