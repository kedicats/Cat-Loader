/* hookcore.h  -  genel (inline) metot kancasi cekirdegi, ARM64.
 * Lua'dan bagimsiz; modloader.c icine #include edilir.
 *
 * Mantik:
 *   hedef fonksiyonun ilk 16 bayti  ->  ldr x17,#8 ; br x17 ; .quad <giris thunk'i>
 *   giris thunk'i:  movz x16,#idx ; ldr x17,lit ; br x17(hk_common)
 *   hk_common (asm): x0-x8, d0-d7'yi yiginda sakla -> hk_pre_c(idx,regs)
 *                    -> (atlanmadiysa) yazmaclari geri yukle, orijinali (orig thunk'i) cagir
 *                    -> donus degerini sakla -> hk_post_c(idx,regs) -> dondur
 *   orig thunk'i: hedefin ezilen 4 komutu (PC-gorece olanlar yeniden yazilmis) + hedef+16'ya atlama
 * Up to eight additional integer/aggregate stack slots are forwarded, including
 * spilled MethodInfo*. More than eight floating argument registers is rejected.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#ifndef HOOKCORE_H
#define HOOKCORE_H
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__arm__) && defined(ML_ARMV7_HOOKS)
#include <pthread.h>
#include "shadowhook.h"
static pthread_once_t hk_arm_once = PTHREAD_ONCE_INIT;
static int hk_arm_status;
static void hk_arm_init(void) { hk_arm_status = shadowhook_init(SHADOWHOOK_MODE_UNIQUE, false); }
#endif

#define HK_MAX 2048
#define HK_SLOT 512            /* bayt; giris + orijinal thunk'i */

/* hk_common register block at sp+80; outgoing stack slots occupy sp+0..63. */
typedef struct {
    uint64_t x[16];            /* x0..x7, then eight incoming stack slots     */
    uint64_t x8;               /* struct donus adresi (dokunma)              */
    uint64_t idx;              /* kanca numarasi                              */
#ifdef __arm__
    uint64_t d[16];            /* logical floating values in soft-float arguments */
    uint64_t rx[4];            /* scalar or words of a value-type result */
#else
    uint64_t d[8];             /* d0..d7 (float arguman yazmaclari, alt bitler) */
    uint64_t rx[2];            /* donus: x0,x1                                */
#endif
    uint64_t rd[4];            /* donus: d0..d3                               */
} HkRegs;

/* ---- modloader.c'nin sagladigi geri cagrilar ---- */
void *hk_pre_c(unsigned idx, HkRegs *r);   /* orijinalin adresi dondurur; NULL = orijinali atla */
void hk_post_c(unsigned idx, HkRegs *r);


/* __clear_cache bionic'te disa aktarilmaz (derleyici-rt'de); kendi onbellek temizligimiz */
static void hk_clear_cache(char *b, char *e) {
#if defined(__aarch64__)
    uint64_t ctr;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t dl = 4u << ((ctr >> 16) & 0xF), il = 4u << (ctr & 0xF);
    for (uintptr_t a = (uintptr_t)b & ~(dl - 1); a < (uintptr_t)e; a += dl) __asm__ volatile("dc cvau, %0" ::"r"(a) : "memory");
    __asm__ volatile("dsb ish" ::: "memory");
    for (uintptr_t a = (uintptr_t)b & ~(il - 1); a < (uintptr_t)e; a += il) __asm__ volatile("ic ivau, %0" ::"r"(a) : "memory");
    __asm__ volatile("dsb ish\n isb" ::: "memory");
#else
    __builtin___clear_cache(b, e);
#endif
}

/* ================= komut yeniden yazma (relocation) ================= */
static int hk_emit_abs_load(uint32_t *o, int rd, uint64_t v) {   /* ldr xRd,#8 ; b #12 ; .quad v  (4 sozcuk) */
    o[0] = 0x58000040u | (uint32_t)rd;      /* ldr xRd, #8 */
    o[1] = 0x14000003u;                      /* b +12 */
    memcpy(&o[2], &v, 8);
    return 4;
}

static int32_t hk_sext(uint32_t v, int bits) {
    uint32_t m = 1u << (bits - 1);
    return (int32_t)((v ^ m) - m);
}

/* hedefteki ilk 4 komutu (in[4], bunlarin adresi pc) o'ya yeniden yazar.
 * Donus: yazilan sozcuk sayisi, hata: -1 (nedeni *why). */
static int hk_reloc(const uint32_t *in, uint64_t pc, uint32_t *o, int omax, const char **why) {
    int n = 0;
    uint64_t lo = pc, hi = pc + 16;
    const char *dummy;
    if (!why) why = &dummy;
    for (int i = 0; i < 4; i++) {
        uint32_t w = in[i];
        uint64_t P = pc + 4u * (uint64_t)i;
        if (omax - n < 8) { *why = "thunk dolu"; return -1; }
        /* BTI: hedefin ortasina atlayabilmek icin korumali sayfa olmamali */
        if (i == 0 && (w & 0xFFFFFF3Fu) == 0xD503241Fu) { *why = "BTI ile basliyor"; return -1; }
        /* kosulsuz sonlandiranlar ilk 3 komutta olamaz (fonksiyon 16 bayttan kisa olabilir) */
        if (i < 3) {
            if ((w & 0xFC000000u) == 0x14000000u) { *why = "Leading b instruction (short function)"; return -1; }
            if ((w & 0xFE000000u) == 0xD6000000u && ((w >> 21) & 0xF) != 1) { *why = "Leading br/ret instruction (short function)"; return -1; }
        }
        if ((w & 0x9F000000u) == 0x90000000u || (w & 0x9F000000u) == 0x10000000u) {          /* adrp / adr */
            int rd = (int)(w & 31);
            uint32_t immlo = (w >> 29) & 3, immhi = (w >> 5) & 0x7FFFF;
            int64_t imm = hk_sext((immhi << 2) | immlo, 21);
            uint64_t v = (w & 0x80000000u) ? ((P & ~0xFFFull) + (uint64_t)(imm << 12)) : (P + (uint64_t)imm);
            n += hk_emit_abs_load(o + n, rd, v);
        } else if ((w & 0x3B000000u) == 0x18000000u) {                                       /* ldr (literal) */
            int rt = (int)(w & 31);
            uint32_t opc = (w >> 30) & 3, vf = (w >> 26) & 1;
            uint64_t addr = P + (uint64_t)((int64_t)hk_sext((w >> 5) & 0x7FFFF, 19) * 4);
            uint32_t ld;
            if (!vf) {
                if (opc == 0) ld = 0xB9400220u | (uint32_t)rt;        /* ldr w,[x17] */
                else if (opc == 1) ld = 0xF9400220u | (uint32_t)rt;   /* ldr x,[x17] */
                else if (opc == 2) ld = 0xB9800220u | (uint32_t)rt;   /* ldrsw x,[x17] */
                else ld = 0xD503201Fu;                                /* prfm -> nop */
            } else {
                if (opc == 0) ld = 0xBD400220u | (uint32_t)rt;        /* ldr s,[x17] */
                else if (opc == 1) ld = 0xFD400220u | (uint32_t)rt;   /* ldr d,[x17] */
                else if (opc == 2) ld = 0x3DC00220u | (uint32_t)rt;   /* ldr q,[x17] */
                else { *why = "ldr literal: bilinmeyen tur"; return -1; }
            }
            n += hk_emit_abs_load(o + n, 17, addr);
            o[n++] = ld;
        } else if ((w & 0xFC000000u) == 0x94000000u) {                                       /* bl */
            uint64_t t = P + (uint64_t)((int64_t)hk_sext(w & 0x3FFFFFF, 26) * 4);
            o[n++] = 0x58000071u;                   /* ldr x17,#12 */
            o[n++] = 0xD63F0220u;                   /* blr x17 */
            o[n++] = 0x14000003u;                   /* b +12 (literali atla) */
            memcpy(&o[n], &t, 8); n += 2;
            if (t >= lo && t < hi) { *why = "bl hedefi ezilen bolgede"; return -1; }
        } else if ((w & 0xFF000010u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u ||
                   (w & 0x7E000000u) == 0x36000000u) {                                       /* b.cond / cbz / tbz */
            int tb = (w & 0x7E000000u) == 0x36000000u;
            uint64_t t;
            uint32_t nw;
            if (tb) { t = P + (uint64_t)((int64_t)hk_sext((w >> 5) & 0x3FFF, 14) * 4); nw = (w & ~(0x3FFFu << 5)) | (2u << 5); }
            else    { t = P + (uint64_t)((int64_t)hk_sext((w >> 5) & 0x7FFFF, 19) * 4); nw = (w & ~(0x7FFFFu << 5)) | (2u << 5); }
            if (t >= lo && t < hi) { *why = "kosullu dal hedefi ezilen bolgede"; return -1; }
            o[n++] = nw;                            /* kosul saglanirsa +8'e (ldr) */
            o[n++] = 0x14000005u;                   /* saglanmazsa +24'e (dizinin sonu) : b +20 */
            o[n++] = 0x58000051u;                   /* ldr x17,#8 */
            o[n++] = 0xD61F0220u;                   /* br x17 */
            memcpy(&o[n], &t, 8); n += 2;
        } else if ((w & 0xFC000000u) == 0x14000000u) {                                       /* b (yalniz 4. komut) */
            uint64_t t = P + (uint64_t)((int64_t)hk_sext(w & 0x3FFFFFF, 26) * 4);
            if (t >= lo && t < hi) { *why = "b hedefi ezilen bolgede"; return -1; }
            o[n++] = 0x58000051u;                   /* ldr x17,#8 */
            o[n++] = 0xD61F0220u;                   /* br x17 */
            memcpy(&o[n], &t, 8); n += 2;
        } else {
            o[n++] = w;
        }
    }
    return n;
}

/* ================= ortak giris (asm) ================= */
#if defined(__aarch64__)
extern void hk_common(void);
__asm__(
    ".text\n"
    ".balign 16\n"
    ".globl hk_common\n"
    ".hidden hk_common\n"
    ".type hk_common,%function\n"
    "hk_common:\n"
    "    .cfi_startproc\n"
    "    sub sp, sp, #336\n"
    "    stp x29, x30, [sp, #64]\n"
    "    .cfi_def_cfa_offset 336\n"
    "    .cfi_offset x29, -272\n"
    "    .cfi_offset x30, -264\n"
    "    mov x29, sp\n"
    "    .cfi_def_cfa_register x29\n"
    "    stp x0, x1, [sp, #80]\n"
    "    stp x2, x3, [sp, #96]\n"
    "    stp x4, x5, [sp, #112]\n"
    "    stp x6, x7, [sp, #128]\n"
    "    stp x8, x16, [sp, #208]\n"
    "    stp d0, d1, [sp, #224]\n"
    "    stp d2, d3, [sp, #240]\n"
    "    stp d4, d5, [sp, #256]\n"
    "    stp d6, d7, [sp, #272]\n"
    "    ldp x9, x10, [sp, #336]\n"
    "    stp x9, x10, [sp, #144]\n"
    "    ldp x9, x10, [sp, #352]\n"
    "    stp x9, x10, [sp, #160]\n"
    "    ldp x9, x10, [sp, #368]\n"
    "    stp x9, x10, [sp, #176]\n"
    "    ldp x9, x10, [sp, #384]\n"
    "    stp x9, x10, [sp, #192]\n"
    "    stp xzr, xzr, [sp, #288]\n"
    "    stp xzr, xzr, [sp, #304]\n"
    "    stp xzr, xzr, [sp, #320]\n"
    "    mov x0, x16\n"
    "    add x1, sp, #80\n"
    "    bl hk_pre_c\n"
    "    mov x17, x0\n"
    "    cbz x17, 1f\n"
    "    ldp x9, x10, [sp, #144]\n"
    "    stp x9, x10, [sp]\n"
    "    ldp x9, x10, [sp, #160]\n"
    "    stp x9, x10, [sp, #16]\n"
    "    ldp x9, x10, [sp, #176]\n"
    "    stp x9, x10, [sp, #32]\n"
    "    ldp x9, x10, [sp, #192]\n"
    "    stp x9, x10, [sp, #48]\n"
    "    ldp x0, x1, [sp, #80]\n"
    "    ldp x2, x3, [sp, #96]\n"
    "    ldp x4, x5, [sp, #112]\n"
    "    ldp x6, x7, [sp, #128]\n"
    "    ldr x8, [sp, #208]\n"
    "    ldp d0, d1, [sp, #224]\n"
    "    ldp d2, d3, [sp, #240]\n"
    "    ldp d4, d5, [sp, #256]\n"
    "    ldp d6, d7, [sp, #272]\n"
    "    blr x17\n"
    "    stp x0, x1, [sp, #288]\n"
    "    stp d0, d1, [sp, #304]\n"
    "    stp d2, d3, [sp, #320]\n"
    "    ldr x0, [sp, #216]\n"
    "    add x1, sp, #80\n"
    "    bl hk_post_c\n"
    "1:\n"
    "    ldp x0, x1, [sp, #288]\n"
    "    ldp d0, d1, [sp, #304]\n"
    "    ldp d2, d3, [sp, #320]\n"
    "    ldp x29, x30, [sp, #64]\n"
    "    add sp, sp, #336\n"
    "    .cfi_restore x29\n"
    "    .cfi_restore x30\n"
    "    .cfi_def_cfa sp, 0\n"
    "    ret\n"
    "    .cfi_endproc\n"
    ".size hk_common, .-hk_common\n"
);
#endif

/* ================= kurulum ================= */

/* giris + orijinal thunk'i (c: HK_SLOT bayt) */
static void hk_build_slot(uint32_t *c, uint64_t t_addr, unsigned idx, uint64_t common, const uint32_t *rl, int n) {
    c[0] = 0xD2800010u | (idx << 5);       /* movz x16,#idx */
    c[1] = 0x58000071u;                    /* ldr x17,#12  (-> c[4]) */
    c[2] = 0xD61F0220u;                    /* br x17 */
    c[3] = 0xD503201Fu;                    /* nop */
    memcpy(&c[4], &common, 8);
    uint32_t *oc = c + 8;                  /* orijinal thunk'i: S+32 */
    memcpy(oc, rl, (size_t)n * 4);
    uint64_t back = t_addr + 16;
    oc[n] = 0x58000051u;                   /* ldr x17,#8 */
    oc[n + 1] = 0xD61F0220u;               /* br x17 */
    memcpy(&oc[n + 2], &back, 8);
}

/* hedefin yeni ilk 16 baytlari: ldr x17,#8 ; br x17 ; .quad giris */
static void hk_patch_words(uint64_t ent, uint32_t pw[4]) {
    pw[0] = 0x58000051u;
    pw[1] = 0xD61F0220u;
    memcpy(&pw[2], &ent, 8);
}
static void hk_err(char *e, size_t n, const char *fmt, const char *a, long b) {
    if (e && n) snprintf(e, n, fmt, a ? a : "", b);
}


/* hedefin ilk 16 baytini yaz. Once mprotect ile; olmazsa sayfayi anonim belleğe kopyalayip
 * mremap ile ATOMIK olarak yerine koy (SELinux dosya-destekli kod sayfasini yazdirmazsa). */
#ifndef MREMAP_MAYMOVE
#define MREMAP_MAYMOVE 1
#endif
#ifndef MREMAP_FIXED
#define MREMAP_FIXED 2
#endif
static int hk_write_remap(uint32_t *t, const uint32_t pw[4], long ps, char *err, size_t en) {
    uintptr_t a = (uintptr_t)t, p0 = a & ~(uintptr_t)(ps - 1);
    size_t len = ((a + 16 - p0) + (size_t)ps - 1) & ~(size_t)(ps - 1);
    uint8_t *tmp = (uint8_t *)mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tmp == MAP_FAILED) { hk_err(err, en, "Could not allocate backup page (errno=%s%ld)", "", errno); return -1; }
    memcpy(tmp, (void *)p0, len);
    memcpy(tmp + (a - p0), pw, 16);
    if (mprotect(tmp, len, PROT_READ | PROT_EXEC) != 0) {
        hk_err(err, en, "Could not make backup page executable (errno=%s%ld)", "", errno);
        munmap(tmp, len);
        return -1;
    }
    hk_clear_cache((char *)tmp, (char *)tmp + len);
    void *r = mremap(tmp, len, len, MREMAP_MAYMOVE | MREMAP_FIXED, (void *)p0);
    if (r == MAP_FAILED) {
        hk_err(err, en, "mremap failed (errno=%s%ld)", "", errno);
        munmap(tmp, len);
        return -1;
    }
    hk_clear_cache((char *)p0, (char *)p0 + len);
    return 0;
}

static int hk_write_code(uint32_t *t, const uint32_t pw[4], int force_remap, char *err, size_t en) {
    long ps = sysconf(_SC_PAGESIZE);
    if (ps < 4096) ps = 4096;
    uintptr_t a = (uintptr_t)t, p0 = a & ~(uintptr_t)(ps - 1);
    size_t len = ((a + 16 - p0) + (size_t)ps - 1) & ~(size_t)(ps - 1);
    if (!force_remap && mprotect((void *)p0, len, PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
        if ((a & 7) == 0) {
            uint64_t lit, head;
            memcpy(&lit, &pw[2], 8);
            memcpy(&head, &pw[0], 8);
            __atomic_store_n((uint64_t *)(void *)(t + 2), lit, __ATOMIC_RELEASE);
            __atomic_store_n((uint64_t *)(void *)t, head, __ATOMIC_RELEASE);
        } else {
            __atomic_store_n(&t[2], pw[2], __ATOMIC_RELEASE);
            __atomic_store_n(&t[3], pw[3], __ATOMIC_RELEASE);
            __atomic_store_n(&t[1], pw[1], __ATOMIC_RELEASE);
            __atomic_store_n(&t[0], pw[0], __ATOMIC_RELEASE);
        }
        mprotect((void *)p0, len, PROT_READ | PROT_EXEC);
        hk_clear_cache((char *)t, (char *)t + 16);
        return 0;
    }
    return hk_write_remap(t, pw, ps, err, en);
}

/* hedef: kodun baslangic adresi.  idx: kanca numarasi.  *orig_out: orijinali cagiran thunk adresi. */
static int hk_install(void *target, unsigned idx, void **orig_out, char *err, size_t en) {
#if defined(__aarch64__)
    uint32_t *t = (uint32_t *)target;
    if (((uintptr_t)t & 3) != 0) { hk_err(err, en, "Target is not 4-byte aligned", "", 0); return -1; }
    uint32_t in[4], rl[40];
    memcpy(in, t, 16);
    const char *why = NULL;
    int n = hk_reloc(in, (uint64_t)(uintptr_t)t, rl, 40, &why);
    if (n < 0) { hk_err(err, en, "Could not relocate instructions: %s", why, 0); return -1; }
    long ps = sysconf(_SC_PAGESIZE);
    if (ps < 4096) ps = 4096;
    int rwx = 1;
    uint8_t *S = (uint8_t *)mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (S == MAP_FAILED) {
        rwx = 0;
        S = (uint8_t *)mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (S == MAP_FAILED) { hk_err(err, en, "Could not allocate thunk memory (errno=%s%ld)", "", errno); return -1; }
    }
    hk_build_slot((uint32_t *)S, (uint64_t)(uintptr_t)t, idx, (uint64_t)(uintptr_t)&hk_common, rl, n);
    hk_clear_cache((char *)S, (char *)S + HK_SLOT);
    if (!rwx && mprotect(S, (size_t)ps, PROT_READ | PROT_EXEC) != 0) {
        hk_err(err, en, "Could not make thunk executable (errno=%s%ld)", "", errno);
        return -1;
    }
    /* hedefi yamala */
    uint32_t pw[4];
    hk_patch_words((uint64_t)(uintptr_t)S, pw);
    if (hk_write_code(t, pw, 0, err, en) != 0) return -1;
    if (orig_out) *orig_out = (void *)(S + 32);
    return 0;
#elif defined(__arm__) && defined(ML_ARMV7_HOOKS)
    extern const char hk_arm_slots[];
    pthread_once(&hk_arm_once, hk_arm_init);
    int status = hk_arm_status;
    if (status != 0 || !shadowhook_hook_func_addr(target, (void *)(hk_arm_slots + 8 * idx), orig_out)) {
        int error = status ? status : shadowhook_get_errno();
        hk_err(err, en, "ARM/Thumb hook installation failed: %s (%ld)", shadowhook_to_errmsg(error), error);
        return -1;
    }
    return 0;
#elif defined(HK_FAKE_INSTALL)
    (void)target; (void)err; (void)en;
    if (orig_out) *orig_out = (void *)(uintptr_t)(0x5000 + 16 * idx);   /* yalnizca bilgisayar testi */
    return 0;
#else
    (void)target; (void)idx; (void)orig_out;
    hk_err(err, en, "Native hook backend unavailable on this platform", "", 0);
    return -1;
#endif
}
#endif
