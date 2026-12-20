/* AAPCS base variant used by armeabi-v7a. The Lua callbacks use logical lanes
 * shared with the AArch64 implementation; managed calls use core registers
 * and the stack even for floating-point arguments. */
#ifdef __ARM_PCS_VFP
#error "The ARMv7 mod bridge requires the Android soft-float calling convention"
#endif
typedef struct {
    uint32_t core[4], result[2];
    HkRegs regs;
} HkArmCall;

_Static_assert(HK_MAX == 2048, "ARM hook slot count");
_Static_assert(offsetof(HkArmCall, result) == 16 &&
               offsetof(HkArmCall, regs) == 24 && sizeof(HkArmCall) == 360,
               "hook_armv7.S stack layout");

static void hk_arm_pack(uint64_t *to, const uint32_t *from, unsigned words) {
    for (unsigned i = 0; i < words; i++) to[i] = from[i];
}
static void hk_arm_unpack(uint32_t *to, const uint64_t *from, unsigned words) {
    for (unsigned i = 0; i < words; i++) to[i] = (uint32_t)from[i];
}
static uint64_t hk_arm_scalar_get(const uint32_t *raw, unsigned size) {
    return raw[0] | (size == 8 ? (uint64_t)raw[1] << 32 : 0);
}
static void hk_arm_scalar_set(uint32_t *raw, unsigned size, uint64_t value) {
    raw[0] = (uint32_t)value;
    if (size == 8) raw[1] = (uint32_t)(value >> 32);
}

static const char *hk_arm_type(void *type, HkArg *arg, uint32_t *align, int *aggregate) {
    arg->ty = type;
    arg->nreg = 1;
    arg->size = (uint8_t)sizeof(uintptr_t);
    *align = 4;
    *aggregate = 0;
    if (A.type_is_byref(type)) { arg->kind = HKA_SKIP; return NULL; }
    int t = A.type_get_type(type);
    if (t == T_VOID) { arg->kind = HKA_VOID; arg->size = 0; return NULL; }
    if (t == T_R4 || t == T_R8) {
        arg->kind = t == T_R4 ? HKA_F32 : HKA_F64;
        arg->size = t == T_R4 ? 4 : 8;
        *align = arg->size;
        return NULL;
    }
    if (is_value_type(type)) {
        void *klass = A.class_from_type(type);
        if (!klass) return "Could not resolve ARM value type";
        int size = A.class_value_size(klass, align);
        if (size < 1 || size > 64 || *align > 8) return "Unsupported ARM value type size or alignment";
        arg->klass = klass;
        arg->size = (uint8_t)size;
        if (A.class_is_enum(klass)) { arg->kind = HKA_INT; return NULL; }
        *aggregate = 1;
        void *fields[4];
        int n = fstruct_fields(klass, fields, 4);
        if (n > 0 && n * 4 == size) {
            arg->kind = HKA_HFA;
            arg->nreg = (uint8_t)n;
        } else {
            arg->kind = size <= 16 ? HKA_SMALL : HKA_SKIP;
            arg->nreg = (uint8_t)((size + 3) / 4);
        }
        return NULL;
    }
    if (is_prim(t) || is_ref_type_enum(t) || t == T_GENERICINST) {
        arg->kind = HKA_INT;
        arg->size = (uint8_t)type_size(type);
        *align = arg->size == 8 ? 8 : 4;
        return NULL;
    }
    return "Unsupported ARM method type";
}

static const char *hk_classify(Hook *h, void *method) {
    uint32_t align;
    int aggregate;
    const char *error = hk_arm_type(A.method_get_return_type(method), &h->ret, &align, &aggregate);
    if (error) return error;
    h->arm_sret = aggregate && h->ret.size > 4;
    unsigned word = h->arm_sret + !h->is_static, fp = 0;
    for (int i = 0; i < h->nparam; i++) {
        HkArg *arg = &h->arg[i];
        error = hk_arm_type(A.method_get_param(method, (uint32_t)i), arg, &align, &aggregate);
        if (error) return error;
        if (align == 8) word = (word + 1) & ~1u;
        arg->word = (uint8_t)word;
        if (arg->kind == HKA_F32 || arg->kind == HKA_F64 || arg->kind == HKA_HFA) {
            arg->reg = (uint8_t)fp;
            fp += arg->nreg;
        } else {
            arg->reg = (uint8_t)(word - h->arm_sret);
        }
        word += (arg->size + 3) / 4;
        if (word > 15 || fp > 16) return "ARM stack argument limit exceeded";
    }
    h->arm_words = (uint8_t)(word + 1); /* MethodInfo* */
    return NULL;
}

static void hk_arm_get(HkRegs *regs, const HkArg *arg, const uint32_t *raw, int result) {
    uint64_t *xs = result ? regs->rx : regs->x;
    uint64_t *ds = result ? regs->rd : regs->d;
    switch (arg->kind) {
    case HKA_INT: xs[arg->reg] = hk_arm_scalar_get(raw, arg->size); break;
    case HKA_F32: case HKA_F64: ds[arg->reg] = hk_arm_scalar_get(raw, arg->size); break;
    case HKA_HFA: hk_arm_pack(ds + arg->reg, raw, arg->nreg); break;
    case HKA_SMALL: hk_arm_pack(xs + arg->reg, raw, arg->nreg); break;
    default: break;
    }
}

static void hk_arm_set(const HkRegs *regs, const HkArg *arg, uint32_t *raw, int result) {
    const uint64_t *xs = result ? regs->rx : regs->x;
    const uint64_t *ds = result ? regs->rd : regs->d;
    switch (arg->kind) {
    case HKA_INT: hk_arm_scalar_set(raw, arg->size, xs[arg->reg]); break;
    case HKA_F32: case HKA_F64: hk_arm_scalar_set(raw, arg->size, ds[arg->reg]); break;
    case HKA_HFA: hk_arm_unpack(raw, ds + arg->reg, arg->nreg); break;
    case HKA_SMALL: hk_arm_unpack(raw, xs + arg->reg, arg->nreg); break;
    default: break;
    }
}

static void hk_arm_result(const Hook *hook, HkArmCall *call, int skipped) {
    if (!hook->arm_sret) {
        hk_arm_set(&call->regs, &hook->ret, call->result, 1);
        return;
    }
    void *destination = (void *)(uintptr_t)call->regs.x8;
    if (hook->ret.kind != HKA_SKIP) {
        uint32_t words[4] = {0};
        hk_arm_set(&call->regs, &hook->ret, words, 1);
        memcpy(destination, words, hook->ret.size);
    } else if (skipped) {
        memset(destination, 0, hook->ret.size);
    }
}

void *hk_arm_pre(unsigned index, HkArmCall *call, const uint32_t *stack, uint32_t *outgoing) {
    void *direct = hk_arm_direct(index);
    if (direct) {
        /* The result slot holds the tail-call flag until the original returns. */
        call->result[0] = 1;
        return direct;
    }
    Hook *hook = &g_hk[index];
    HkRegs *regs = &call->regs;
    uint32_t words[16];
    memcpy(words, call->core, sizeof call->core);
    size_t stack_words = hook->arm_words > 4 ? hook->arm_words - 4 : 0;
    if (stack_words) memcpy(words + 4, stack, stack_words * sizeof(uint32_t));
    memset(regs, 0, sizeof *regs);
    memset(call->result, 0, sizeof call->result);
    regs->idx = index;
    if (hook->arm_sret) regs->x8 = words[0];
    if (!hook->is_static) regs->x[0] = words[hook->arm_sret];
    for (int i = 0; i < hook->nparam; i++) {
        HkArg *arg = &hook->arg[i];
        hk_arm_get(regs, arg, words + arg->word, 0);
    }
    void *original = hk_pre_c(index, regs);
    if (!original) {
        hk_arm_result(hook, call, 1);
        return NULL;
    }
    for (int i = 0; i < hook->nparam; i++) {
        HkArg *arg = &hook->arg[i];
        hk_arm_set(regs, arg, words + arg->word, 0);
    }
    memcpy(call->core, words, sizeof call->core);
    if (stack_words) memcpy(outgoing, words + 4, stack_words * sizeof(uint32_t));
    return original;
}

void hk_arm_post(HkArmCall *call) {
    HkRegs *regs = &call->regs;
    unsigned index = (unsigned)regs->idx;
    Hook *hook = &g_hk[index];
    const void *value = hook->arm_sret ? (void *)(uintptr_t)regs->x8 : call->result;
    if (hook->ret.kind != HKA_SKIP && hook->ret.size) {
        uint32_t words[4] = {0};
        memcpy(words, value, hook->arm_sret ? hook->ret.size : (hook->ret.size < 4 ? 4 : hook->ret.size));
        hk_arm_get(regs, &hook->ret, words, 1);
    }
    hk_post_c(index, regs);
    hk_arm_result(hook, call, 0);
}
