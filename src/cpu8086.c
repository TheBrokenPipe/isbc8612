#include "cpu8086.h"

#include <stdio.h>
#include <string.h>

enum {
    REG_AX, REG_CX, REG_DX, REG_BX, REG_SP, REG_BP, REG_SI, REG_DI
};

static uint8_t parity8(uint8_t value)
{
    value ^= value >> 4;
    value &= 0x0F;
    return (uint8_t) ((0x9669u >> value) & 1u);
}

static uint32_t linear_addr(uint16_t seg, uint16_t off)
{
    return (((uint32_t) seg << 4) + off) & 0xFFFFFu;
}

static uint8_t mem_read8(cpu8086_t *cpu, uint16_t seg, uint16_t off)
{
    return cpu->mem_read8(cpu->mem_ctx, linear_addr(seg, off));
}

static uint16_t mem_read16(cpu8086_t *cpu, uint16_t seg, uint16_t off)
{
    uint8_t lo = mem_read8(cpu, seg, off);
    uint8_t hi = mem_read8(cpu, seg, (uint16_t) (off + 1));
    return (uint16_t) (lo | ((uint16_t) hi << 8));
}

static void mem_write8(cpu8086_t *cpu, uint16_t seg, uint16_t off, uint8_t value)
{
    cpu->mem_write8(cpu->mem_ctx, linear_addr(seg, off), value);
}

static void mem_write16(cpu8086_t *cpu, uint16_t seg, uint16_t off, uint16_t value)
{
    mem_write8(cpu, seg, off, (uint8_t) value);
    mem_write8(cpu, seg, (uint16_t) (off + 1), (uint8_t) (value >> 8));
}

static uint8_t fetch8(cpu8086_t *cpu)
{
    uint8_t value = mem_read8(cpu, cpu->regs.cs, cpu->regs.ip);
    cpu->regs.ip++;
    return value;
}

static uint16_t fetch16(cpu8086_t *cpu)
{
    uint16_t value = mem_read16(cpu, cpu->regs.cs, cpu->regs.ip);
    cpu->regs.ip += 2;
    return value;
}

static uint16_t *reg16_ptr(cpu8086_t *cpu, int reg)
{
    switch (reg & 7) {
    case REG_AX: return &cpu->regs.ax;
    case REG_CX: return &cpu->regs.cx;
    case REG_DX: return &cpu->regs.dx;
    case REG_BX: return &cpu->regs.bx;
    case REG_SP: return &cpu->regs.sp;
    case REG_BP: return &cpu->regs.bp;
    case REG_SI: return &cpu->regs.si;
    default: return &cpu->regs.di;
    }
}

static uint8_t reg8_get(cpu8086_t *cpu, int reg)
{
    switch (reg & 7) {
    case 0: return (uint8_t) cpu->regs.ax;
    case 1: return (uint8_t) cpu->regs.cx;
    case 2: return (uint8_t) cpu->regs.dx;
    case 3: return (uint8_t) cpu->regs.bx;
    case 4: return (uint8_t) (cpu->regs.ax >> 8);
    case 5: return (uint8_t) (cpu->regs.cx >> 8);
    case 6: return (uint8_t) (cpu->regs.dx >> 8);
    default: return (uint8_t) (cpu->regs.bx >> 8);
    }
}

static void reg8_set(cpu8086_t *cpu, int reg, uint8_t value)
{
    switch (reg & 7) {
    case 0: cpu->regs.ax = (cpu->regs.ax & 0xFF00) | value; break;
    case 1: cpu->regs.cx = (cpu->regs.cx & 0xFF00) | value; break;
    case 2: cpu->regs.dx = (cpu->regs.dx & 0xFF00) | value; break;
    case 3: cpu->regs.bx = (cpu->regs.bx & 0xFF00) | value; break;
    case 4: cpu->regs.ax = (cpu->regs.ax & 0x00FF) | ((uint16_t) value << 8); break;
    case 5: cpu->regs.cx = (cpu->regs.cx & 0x00FF) | ((uint16_t) value << 8); break;
    case 6: cpu->regs.dx = (cpu->regs.dx & 0x00FF) | ((uint16_t) value << 8); break;
    case 7: cpu->regs.bx = (cpu->regs.bx & 0x00FF) | ((uint16_t) value << 8); break;
    }
}

static uint16_t seg_read(cpu8086_t *cpu, int sreg)
{
    switch (sreg & 3) {
    case 0: return cpu->regs.es;
    case 1: return cpu->regs.cs;
    case 2: return cpu->regs.ss;
    default: return cpu->regs.ds;
    }
}

static void seg_write(cpu8086_t *cpu, int sreg, uint16_t value)
{
    switch (sreg & 3) {
    case 0: cpu->regs.es = value; break;
    case 1: cpu->regs.cs = value; break;
    case 2: cpu->regs.ss = value; break;
    case 3: cpu->regs.ds = value; break;
    }
}

static void set_flag(cpu8086_t *cpu, uint16_t flag, int cond)
{
    if (cond)
        cpu->regs.flags |= flag;
    else
        cpu->regs.flags &= (uint16_t) ~flag;
}

static void set_szp8(cpu8086_t *cpu, uint8_t value)
{
    set_flag(cpu, FLAG_SF, value & 0x80);
    set_flag(cpu, FLAG_ZF, value == 0);
    set_flag(cpu, FLAG_PF, parity8(value));
}

static void set_szp16(cpu8086_t *cpu, uint16_t value)
{
    set_flag(cpu, FLAG_SF, value & 0x8000);
    set_flag(cpu, FLAG_ZF, value == 0);
    set_flag(cpu, FLAG_PF, parity8((uint8_t) value));
}

static void logic8(cpu8086_t *cpu, uint8_t value)
{
    set_flag(cpu, FLAG_CF, 0);
    set_flag(cpu, FLAG_OF, 0);
    set_flag(cpu, FLAG_AF, 0);
    set_szp8(cpu, value);
}

static void logic16(cpu8086_t *cpu, uint16_t value)
{
    set_flag(cpu, FLAG_CF, 0);
    set_flag(cpu, FLAG_OF, 0);
    set_flag(cpu, FLAG_AF, 0);
    set_szp16(cpu, value);
}

static uint8_t add8(cpu8086_t *cpu, uint8_t a, uint8_t b, uint8_t carry)
{
    uint16_t res = (uint16_t) a + b + carry;
    uint8_t out = (uint8_t) res;
    set_flag(cpu, FLAG_CF, res > 0xFF);
    set_flag(cpu, FLAG_AF, ((a ^ b ^ out) & 0x10) != 0);
    set_flag(cpu, FLAG_OF, (~(a ^ b) & (a ^ out) & 0x80) != 0);
    set_szp8(cpu, out);
    return out;
}

static uint16_t add16(cpu8086_t *cpu, uint16_t a, uint16_t b, uint16_t carry)
{
    uint32_t res = (uint32_t) a + b + carry;
    uint16_t out = (uint16_t) res;
    set_flag(cpu, FLAG_CF, res > 0xFFFF);
    set_flag(cpu, FLAG_AF, ((a ^ b ^ out) & 0x10) != 0);
    set_flag(cpu, FLAG_OF, (~(a ^ b) & (a ^ out) & 0x8000) != 0);
    set_szp16(cpu, out);
    return out;
}

static uint8_t sub8(cpu8086_t *cpu, uint8_t a, uint8_t b, uint8_t borrow)
{
    uint16_t res = (uint16_t) a - b - borrow;
    uint8_t out = (uint8_t) res;
    set_flag(cpu, FLAG_CF, (uint16_t) a < (uint16_t) b + borrow);
    set_flag(cpu, FLAG_AF, ((a ^ b ^ out) & 0x10) != 0);
    set_flag(cpu, FLAG_OF, ((a ^ b) & (a ^ out) & 0x80) != 0);
    set_szp8(cpu, out);
    return out;
}

static uint16_t sub16(cpu8086_t *cpu, uint16_t a, uint16_t b, uint16_t borrow)
{
    uint32_t res = (uint32_t) a - b - borrow;
    uint16_t out = (uint16_t) res;
    set_flag(cpu, FLAG_CF, (uint32_t) a < (uint32_t) b + borrow);
    set_flag(cpu, FLAG_AF, ((a ^ b ^ out) & 0x10) != 0);
    set_flag(cpu, FLAG_OF, ((a ^ b) & (a ^ out) & 0x8000) != 0);
    set_szp16(cpu, out);
    return out;
}

static void push16(cpu8086_t *cpu, uint16_t value)
{
    cpu->regs.sp -= 2;
    mem_write16(cpu, cpu->regs.ss, cpu->regs.sp, value);
}

static uint16_t pop16(cpu8086_t *cpu)
{
    uint16_t value = mem_read16(cpu, cpu->regs.ss, cpu->regs.sp);
    cpu->regs.sp += 2;
    return value;
}

typedef struct {
    uint8_t mod;
    uint8_t reg;
    uint8_t rm;
    uint16_t disp;
    int disp_size;
} modrm_t;

typedef struct {
    int is_reg;
    uint16_t seg;
    uint16_t off;
    uint8_t reg_index;
} operand_ref_t;

static modrm_t decode_modrm(cpu8086_t *cpu)
{
    modrm_t m;
    uint8_t b = fetch8(cpu);
    m.mod = (b >> 6) & 3;
    m.reg = (b >> 3) & 7;
    m.rm = b & 7;
    m.disp = 0;
    m.disp_size = 0;
    if (m.mod == 0 && m.rm == 6) {
        m.disp = fetch16(cpu);
        m.disp_size = 2;
    } else if (m.mod == 1) {
        m.disp = (uint16_t) (int16_t) (int8_t) fetch8(cpu);
        m.disp_size = 1;
    } else if (m.mod == 2) {
        m.disp = fetch16(cpu);
        m.disp_size = 2;
    }
    return m;
}

static operand_ref_t decode_rm_ref(cpu8086_t *cpu, modrm_t m)
{
    operand_ref_t ref;
    uint16_t base = 0;
    uint16_t seg = cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds;

    memset(&ref, 0, sizeof(ref));
    if (m.mod == 3) {
        ref.is_reg = 1;
        ref.reg_index = m.rm;
        return ref;
    }

    switch (m.rm) {
    case 0: base = cpu->regs.bx + cpu->regs.si; break;
    case 1: base = cpu->regs.bx + cpu->regs.di; break;
    case 2: base = cpu->regs.bp + cpu->regs.si; if (!cpu->has_seg_override) seg = cpu->regs.ss; break;
    case 3: base = cpu->regs.bp + cpu->regs.di; if (!cpu->has_seg_override) seg = cpu->regs.ss; break;
    case 4: base = cpu->regs.si; break;
    case 5: base = cpu->regs.di; break;
    case 6:
        if (m.mod == 0) base = 0;
        else { base = cpu->regs.bp; if (!cpu->has_seg_override) seg = cpu->regs.ss; }
        break;
    case 7: base = cpu->regs.bx; break;
    }

    ref.seg = seg;
    ref.off = (uint16_t) (base + m.disp);
    return ref;
}

static uint8_t read_rm8(cpu8086_t *cpu, operand_ref_t ref)
{
    return ref.is_reg ? reg8_get(cpu, ref.reg_index) : mem_read8(cpu, ref.seg, ref.off);
}

static uint16_t read_rm16(cpu8086_t *cpu, operand_ref_t ref)
{
    return ref.is_reg ? *reg16_ptr(cpu, ref.reg_index) : mem_read16(cpu, ref.seg, ref.off);
}

static void write_rm8(cpu8086_t *cpu, operand_ref_t ref, uint8_t value)
{
    if (ref.is_reg) reg8_set(cpu, ref.reg_index, value);
    else mem_write8(cpu, ref.seg, ref.off, value);
}

static void write_rm16(cpu8086_t *cpu, operand_ref_t ref, uint16_t value)
{
    if (ref.is_reg) *reg16_ptr(cpu, ref.reg_index) = value;
    else mem_write16(cpu, ref.seg, ref.off, value);
}

static int cond_true(cpu8086_t *cpu, int cc)
{
    int of = !!(cpu->regs.flags & FLAG_OF);
    int cf = !!(cpu->regs.flags & FLAG_CF);
    int zf = !!(cpu->regs.flags & FLAG_ZF);
    int sf = !!(cpu->regs.flags & FLAG_SF);
    int pf = !!(cpu->regs.flags & FLAG_PF);
    switch (cc & 0x0F) {
    case 0x0: return of;
    case 0x1: return !of;
    case 0x2: return cf;
    case 0x3: return !cf;
    case 0x4: return zf;
    case 0x5: return !zf;
    case 0x6: return cf || zf;
    case 0x7: return !cf && !zf;
    case 0x8: return sf;
    case 0x9: return !sf;
    case 0xA: return pf;
    case 0xB: return !pf;
    case 0xC: return sf != of;
    case 0xD: return sf == of;
    case 0xE: return zf || (sf != of);
    default: return !zf && (sf == of);
    }
}

static void do_int(cpu8086_t *cpu, uint8_t num)
{
    push16(cpu, cpu->regs.flags);
    push16(cpu, cpu->regs.cs);
    push16(cpu, cpu->regs.ip);
    cpu->regs.flags &= (uint16_t) ~(FLAG_IF | FLAG_TF);
    cpu->regs.ip = cpu->mem_read16(cpu->mem_ctx, ((uint32_t) num * 4) & 0xFFFFFu);
    cpu->regs.cs = cpu->mem_read16(cpu->mem_ctx, (((uint32_t) num * 4) + 2) & 0xFFFFFu);
}

static void step_string_index(cpu8086_t *cpu, uint16_t *reg, int size)
{
    if (cpu->regs.flags & FLAG_DF)
        *reg = (uint16_t) (*reg - size);
    else
        *reg = (uint16_t) (*reg + size);
}

static void xchg8(cpu8086_t *cpu, operand_ref_t ref, int reg)
{
    uint8_t a = read_rm8(cpu, ref);
    uint8_t b = reg8_get(cpu, reg);
    write_rm8(cpu, ref, b);
    reg8_set(cpu, reg, a);
}

static void xchg16(cpu8086_t *cpu, operand_ref_t ref, int reg)
{
    uint16_t a = read_rm16(cpu, ref);
    uint16_t b = *reg16_ptr(cpu, reg);
    write_rm16(cpu, ref, b);
    *reg16_ptr(cpu, reg) = a;
}

static uint8_t shift_rotate8(cpu8086_t *cpu, uint8_t value, uint8_t subop, unsigned count)
{
    unsigned i;
    uint8_t original = value;

    if (count == 0)
        return value;

    count &= 0xFF;
    if (count == 0)
        return value;

    for (i = 0; i < count; i++) {
        uint8_t old_cf = !!(cpu->regs.flags & FLAG_CF);
        switch (subop & 7) {
        case 0: {
            uint8_t msb = value >> 7;
            value = (uint8_t) ((value << 1) | msb);
            set_flag(cpu, FLAG_CF, msb);
            break;
        }
        case 1: {
            uint8_t lsb = value & 1;
            value = (uint8_t) ((value >> 1) | (lsb << 7));
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        case 2: {
            uint8_t msb = value >> 7;
            value = (uint8_t) ((value << 1) | old_cf);
            set_flag(cpu, FLAG_CF, msb);
            break;
        }
        case 3: {
            uint8_t lsb = value & 1;
            value = (uint8_t) ((value >> 1) | (old_cf << 7));
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        case 4:
        case 6: {
            uint8_t msb = value >> 7;
            value = (uint8_t) (value << 1);
            set_flag(cpu, FLAG_CF, msb);
            break;
        }
        case 5: {
            uint8_t lsb = value & 1;
            value = (uint8_t) (value >> 1);
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        case 7: {
            uint8_t lsb = value & 1;
            value = (uint8_t) ((value >> 1) | (value & 0x80));
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        }
    }

    switch (subop & 7) {
    case 0:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 7) ^ !!(cpu->regs.flags & FLAG_CF)) & 1);
        break;
    case 1:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 7) ^ ((value >> 6) & 1)) & 1);
        break;
    case 2:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 7) ^ !!(cpu->regs.flags & FLAG_CF)) & 1);
        break;
    case 3:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 7) ^ ((value >> 6) & 1)) & 1);
        break;
    case 4:
    case 6:
        set_szp8(cpu, value);
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 7) ^ !!(cpu->regs.flags & FLAG_CF)) & 1);
        break;
    case 5:
        set_szp8(cpu, value);
        if (count == 1)
            set_flag(cpu, FLAG_OF, original & 0x80);
        break;
    case 7:
        set_szp8(cpu, value);
        if (count == 1)
            set_flag(cpu, FLAG_OF, 0);
        break;
    }

    return value;
}

static uint16_t shift_rotate16(cpu8086_t *cpu, uint16_t value, uint8_t subop, unsigned count)
{
    unsigned i;
    uint16_t original = value;

    if (count == 0)
        return value;

    count &= 0xFF;
    if (count == 0)
        return value;

    for (i = 0; i < count; i++) {
        uint16_t old_cf = !!(cpu->regs.flags & FLAG_CF);
        switch (subop & 7) {
        case 0: {
            uint16_t msb = value >> 15;
            value = (uint16_t) ((value << 1) | msb);
            set_flag(cpu, FLAG_CF, msb);
            break;
        }
        case 1: {
            uint16_t lsb = value & 1;
            value = (uint16_t) ((value >> 1) | (lsb << 15));
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        case 2: {
            uint16_t msb = value >> 15;
            value = (uint16_t) ((value << 1) | old_cf);
            set_flag(cpu, FLAG_CF, msb);
            break;
        }
        case 3: {
            uint16_t lsb = value & 1;
            value = (uint16_t) ((value >> 1) | (old_cf << 15));
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        case 4:
        case 6: {
            uint16_t msb = value >> 15;
            value = (uint16_t) (value << 1);
            set_flag(cpu, FLAG_CF, msb);
            break;
        }
        case 5: {
            uint16_t lsb = value & 1;
            value = (uint16_t) (value >> 1);
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        case 7: {
            uint16_t lsb = value & 1;
            value = (uint16_t) ((value >> 1) | (value & 0x8000));
            set_flag(cpu, FLAG_CF, lsb);
            break;
        }
        }
    }

    switch (subop & 7) {
    case 0:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 15) ^ !!(cpu->regs.flags & FLAG_CF)) & 1);
        break;
    case 1:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 15) ^ ((value >> 14) & 1)) & 1);
        break;
    case 2:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 15) ^ !!(cpu->regs.flags & FLAG_CF)) & 1);
        break;
    case 3:
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 15) ^ ((value >> 14) & 1)) & 1);
        break;
    case 4:
    case 6:
        set_szp16(cpu, value);
        if (count == 1)
            set_flag(cpu, FLAG_OF, ((value >> 15) ^ !!(cpu->regs.flags & FLAG_CF)) & 1);
        break;
    case 5:
        set_szp16(cpu, value);
        if (count == 1)
            set_flag(cpu, FLAG_OF, original & 0x8000);
        break;
    case 7:
        set_szp16(cpu, value);
        if (count == 1)
            set_flag(cpu, FLAG_OF, 0);
        break;
    }

    return value;
}

static void do_divide_error(cpu8086_t *cpu)
{
    do_int(cpu, 0);
}

static uint8_t inc8(cpu8086_t *cpu, uint8_t value)
{
    uint16_t saved_cf = cpu->regs.flags & FLAG_CF;
    uint8_t out = add8(cpu, value, 1, 0);
    cpu->regs.flags = (uint16_t) ((cpu->regs.flags & ~FLAG_CF) | saved_cf);
    return out;
}

static uint16_t inc16(cpu8086_t *cpu, uint16_t value)
{
    uint16_t saved_cf = cpu->regs.flags & FLAG_CF;
    uint16_t out = add16(cpu, value, 1, 0);
    cpu->regs.flags = (uint16_t) ((cpu->regs.flags & ~FLAG_CF) | saved_cf);
    return out;
}

static uint8_t dec8(cpu8086_t *cpu, uint8_t value)
{
    uint16_t saved_cf = cpu->regs.flags & FLAG_CF;
    uint8_t out = sub8(cpu, value, 1, 0);
    cpu->regs.flags = (uint16_t) ((cpu->regs.flags & ~FLAG_CF) | saved_cf);
    return out;
}

static uint16_t dec16(cpu8086_t *cpu, uint16_t value)
{
    uint16_t saved_cf = cpu->regs.flags & FLAG_CF;
    uint16_t out = sub16(cpu, value, 1, 0);
    cpu->regs.flags = (uint16_t) ((cpu->regs.flags & ~FLAG_CF) | saved_cf);
    return out;
}

static void daa(cpu8086_t *cpu)
{
    uint8_t al = (uint8_t) cpu->regs.ax;
    uint8_t old_al = al;
    int old_cf = !!(cpu->regs.flags & FLAG_CF);
    int old_af = !!(cpu->regs.flags & FLAG_AF);

    if ((al & 0x0F) > 9 || (cpu->regs.flags & FLAG_AF)) {
        al = (uint8_t) (al + 0x06);
        set_flag(cpu, FLAG_AF, 1);
    } else {
        set_flag(cpu, FLAG_AF, 0);
    }

    if (old_cf || old_al > 0x9F || (!old_af && old_al > 0x99)) {
        al = (uint8_t) (al + 0x60);
        set_flag(cpu, FLAG_CF, 1);
    } else {
        set_flag(cpu, FLAG_CF, 0);
    }

    reg8_set(cpu, 0, al);
    set_szp8(cpu, al);
}

static void das(cpu8086_t *cpu)
{
    uint8_t al = (uint8_t) cpu->regs.ax;
    uint8_t old_al = al;
    int old_cf = !!(cpu->regs.flags & FLAG_CF);
    int old_af = !!(cpu->regs.flags & FLAG_AF);

    if ((al & 0x0F) > 9 || (cpu->regs.flags & FLAG_AF)) {
        al = (uint8_t) (al - 0x06);
        set_flag(cpu, FLAG_AF, 1);
    } else {
        set_flag(cpu, FLAG_AF, 0);
    }

    if (old_cf || old_al > 0x9F || (old_al > 0x99 && !old_af)) {
        al = (uint8_t) (al - 0x60);
        set_flag(cpu, FLAG_CF, 1);
    } else {
        set_flag(cpu, FLAG_CF, 0);
    }

    reg8_set(cpu, 0, al);
    set_szp8(cpu, al);
}

static void aaa(cpu8086_t *cpu)
{
    uint8_t al = (uint8_t) cpu->regs.ax;
    uint8_t ah = (uint8_t) (cpu->regs.ax >> 8);

    if ((al & 0x0F) > 9 || (cpu->regs.flags & FLAG_AF)) {
        al = (uint8_t) (al + 0x06);
        ah = (uint8_t) (ah + 0x01);
        set_flag(cpu, FLAG_AF, 1);
        set_flag(cpu, FLAG_CF, 1);
    } else {
        set_flag(cpu, FLAG_AF, 0);
        set_flag(cpu, FLAG_CF, 0);
    }

    al &= 0x0F;
    cpu->regs.ax = (uint16_t) (al | (ah << 8));
}

static void aas(cpu8086_t *cpu)
{
    uint8_t al = (uint8_t) cpu->regs.ax;
    uint8_t ah = (uint8_t) (cpu->regs.ax >> 8);

    if ((al & 0x0F) > 9 || (cpu->regs.flags & FLAG_AF)) {
        al = (uint8_t) (al - 0x06);
        ah = (uint8_t) (ah - 0x01);
        set_flag(cpu, FLAG_AF, 1);
        set_flag(cpu, FLAG_CF, 1);
    } else {
        set_flag(cpu, FLAG_AF, 0);
        set_flag(cpu, FLAG_CF, 0);
    }

    al &= 0x0F;
    cpu->regs.ax = (uint16_t) (al | (ah << 8));
}

void cpu8086_init(cpu8086_t *cpu)
{
    memset(cpu, 0, sizeof(*cpu));
}

void cpu8086_reset(cpu8086_t *cpu)
{
    cpu->regs.cs = 0xFFFF;
    cpu->regs.ip = 0x0000;
    cpu->regs.flags = 0xF002;
    cpu->halted = 0;
    cpu->has_seg_override = 0;
    cpu->rep_prefix = 0;
}

int cpu8086_step(cpu8086_t *cpu)
{
    uint8_t op;
    cpu->has_seg_override = 0;
    cpu->rep_prefix = 0;

    for (;;) {
        op = fetch8(cpu);
        if (op == 0x26) cpu->seg_override = cpu->regs.es, cpu->has_seg_override = 1;
        else if (op == 0x2E) cpu->seg_override = cpu->regs.cs, cpu->has_seg_override = 1;
        else if (op == 0x36) cpu->seg_override = cpu->regs.ss, cpu->has_seg_override = 1;
        else if (op == 0x3E) cpu->seg_override = cpu->regs.ds, cpu->has_seg_override = 1;
        else if (op == 0xF2 || op == 0xF3) cpu->rep_prefix = op;
        else break;
    }

    if ((op & 0xF0) == 0x60)
        op = (uint8_t) (op + 0x10);
    else if (op == 0xC0)
        op = 0xC2;
    else if (op == 0xC1)
        op = 0xC3;
    else if (op == 0xC8)
        op = 0xCA;
    else if (op == 0xC9)
        op = 0xCB;

    switch (op) {
    case 0x90: break;
    case 0xF4: cpu->halted = 1; break;
    case 0x9C: push16(cpu, cpu->regs.flags); break;
    case 0x06: push16(cpu, cpu->regs.es); break;
    case 0x07: cpu->regs.es = pop16(cpu); break;
    case 0x0E: push16(cpu, cpu->regs.cs); break;
    case 0x16: push16(cpu, cpu->regs.ss); break;
    case 0x17: cpu->regs.ss = pop16(cpu); break;
    case 0x1E: push16(cpu, cpu->regs.ds); break;
    case 0x1F: cpu->regs.ds = pop16(cpu); break;
    case 0x9D: cpu->regs.flags = (uint16_t) ((pop16(cpu) & 0x0FD5) | 0xF002); break;
    case 0x9E: {
        uint16_t sahf_mask = FLAG_SF | FLAG_ZF | FLAG_AF | FLAG_PF | FLAG_CF;
        uint16_t ah = (uint16_t) ((cpu->regs.ax >> 8) & 0xFF);
        cpu->regs.flags = (uint16_t) ((cpu->regs.flags & ~sahf_mask) | (ah & sahf_mask) | 0xF002);
    } break;
    case 0x9F: cpu->regs.ax = (uint16_t) ((cpu->regs.ax & 0x00FF) | ((cpu->regs.flags & 0xFF) << 8)); break;
    case 0x98: cpu->regs.ax = (uint16_t) (int16_t) (int8_t) (cpu->regs.ax & 0xFF); break;
    case 0x99: cpu->regs.dx = (cpu->regs.ax & 0x8000) ? 0xFFFF : 0x0000; break;
    case 0x27: daa(cpu); break;
    case 0x2F: das(cpu); break;
    case 0x37: aaa(cpu); break;
    case 0x3F: aas(cpu); break;
    case 0xD4: {
        uint8_t base = fetch8(cpu);
        uint8_t al = (uint8_t) cpu->regs.ax;
        if (base == 0) {
            logic8(cpu, 0);
            do_divide_error(cpu);
            break;
        }
        cpu->regs.ax = (uint16_t) (((uint16_t) (al / base) << 8) | (uint16_t) (al % base));
        set_szp8(cpu, (uint8_t) cpu->regs.ax);
    } break;
    case 0xD5: {
        uint8_t base = fetch8(cpu);
        uint8_t al = (uint8_t) cpu->regs.ax;
        uint8_t ah = (uint8_t) (cpu->regs.ax >> 8);
        reg8_set(cpu, 0, (uint8_t) (al + (uint8_t) (ah * base)));
        reg8_set(cpu, 4, 0);
        set_szp8(cpu, (uint8_t) cpu->regs.ax);
    } break;
    case 0xD6:
        reg8_set(cpu, 0, (cpu->regs.flags & FLAG_CF) ? 0xFF : 0x00);
        break;
    case 0xD7:
        reg8_set(cpu, 0, mem_read8(cpu,
            cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds,
            (uint16_t) (cpu->regs.bx + (uint8_t) cpu->regs.ax)));
        break;
    case 0xD8:
    case 0xD9:
    case 0xDA:
    case 0xDB:
    case 0xDC:
    case 0xDD:
    case 0xDE:
    case 0xDF:
        (void) decode_modrm(cpu);
        break;
    case 0xF8: set_flag(cpu, FLAG_CF, 0); break;
    case 0xF9: set_flag(cpu, FLAG_CF, 1); break;
    case 0xFA: set_flag(cpu, FLAG_IF, 0); break;
    case 0xFB: set_flag(cpu, FLAG_IF, 1); break;
    case 0xFC: set_flag(cpu, FLAG_DF, 0); break;
    case 0xFD: set_flag(cpu, FLAG_DF, 1); break;
    case 0xF5: cpu->regs.flags ^= FLAG_CF; break;
    case 0xCD: do_int(cpu, fetch8(cpu)); break;
    case 0xCC: do_int(cpu, 3); break;
    case 0xCE: if (cpu->regs.flags & FLAG_OF) do_int(cpu, 4); break;
    case 0xCF: cpu->regs.ip = pop16(cpu); cpu->regs.cs = pop16(cpu); cpu->regs.flags = (uint16_t) ((pop16(cpu) & 0x0FD5) | 0xF002); break;
    case 0xC3: cpu->regs.ip = pop16(cpu); break;
    case 0xC2: {
        uint16_t adjust = fetch16(cpu);
        cpu->regs.ip = pop16(cpu);
        cpu->regs.sp = (uint16_t) (cpu->regs.sp + adjust);
    } break;
    case 0xCB: cpu->regs.ip = pop16(cpu); cpu->regs.cs = pop16(cpu); break;
    case 0xCA: {
        uint16_t adjust = fetch16(cpu);
        cpu->regs.ip = pop16(cpu);
        cpu->regs.cs = pop16(cpu);
        cpu->regs.sp = (uint16_t) (cpu->regs.sp + adjust);
    } break;
    case 0xE8: {
        int16_t rel = (int16_t) fetch16(cpu);
        uint16_t next_ip = cpu->regs.ip;
        push16(cpu, next_ip);
        cpu->regs.ip = (uint16_t) (next_ip + rel);
    } break;
    case 0xE9: {
        int16_t rel = (int16_t) fetch16(cpu);
        uint16_t next_ip = cpu->regs.ip;
        cpu->regs.ip = (uint16_t) (next_ip + rel);
    } break;
    case 0xEB: {
        int8_t rel = (int8_t) fetch8(cpu);
        uint16_t next_ip = cpu->regs.ip;
        cpu->regs.ip = (uint16_t) (next_ip + rel);
    } break;
    case 0xEA: { uint16_t off = fetch16(cpu), seg = fetch16(cpu); cpu->regs.ip = off; cpu->regs.cs = seg; } break;
    case 0x9A: { uint16_t off = fetch16(cpu), seg = fetch16(cpu); push16(cpu, cpu->regs.cs); push16(cpu, cpu->regs.ip); cpu->regs.cs = seg; cpu->regs.ip = off; } break;
    case 0xA8: logic8(cpu, (uint8_t) cpu->regs.ax & fetch8(cpu)); break;
    case 0xA9: logic16(cpu, cpu->regs.ax & fetch16(cpu)); break;

    default:
        if ((op & 0xF8) == 0xB8) *reg16_ptr(cpu, op & 7) = fetch16(cpu);
        else if ((op & 0xF8) == 0xB0) reg8_set(cpu, op & 7, fetch8(cpu));
        else if ((op & 0xF8) == 0x90) { uint16_t tmp = cpu->regs.ax; cpu->regs.ax = *reg16_ptr(cpu, op & 7); *reg16_ptr(cpu, op & 7) = tmp; }
        else if ((op & 0xF8) == 0x50) {
            if ((op & 7) == REG_SP)
                push16(cpu, (uint16_t) (cpu->regs.sp - 2));
            else
                push16(cpu, *reg16_ptr(cpu, op & 7));
        }
        else if ((op & 0xF8) == 0x58) *reg16_ptr(cpu, op & 7) = pop16(cpu);
        else if ((op & 0xF8) == 0x40) *reg16_ptr(cpu, op & 7) = inc16(cpu, *reg16_ptr(cpu, op & 7));
        else if ((op & 0xF8) == 0x48) *reg16_ptr(cpu, op & 7) = dec16(cpu, *reg16_ptr(cpu, op & 7));
        else if ((op & 0xF0) == 0x70) {
            int8_t rel = (int8_t) fetch8(cpu);
            uint16_t next_ip = cpu->regs.ip;
            if (cond_true(cpu, op & 0x0F))
                cpu->regs.ip = (uint16_t) (next_ip + rel);
        }
        else if (op == 0x04 || op == 0x0C || op == 0x14 || op == 0x1C || op == 0x24 || op == 0x2C || op == 0x34 || op == 0x3C) {
            uint8_t imm = fetch8(cpu);
            uint8_t al = (uint8_t) cpu->regs.ax;
            uint8_t out = al;
            switch ((op >> 3) & 7) {
            case 0: out = add8(cpu, al, imm, 0); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 1: out = al | imm; logic8(cpu, out); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 2: out = add8(cpu, al, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 3: out = sub8(cpu, al, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 4: out = al & imm; logic8(cpu, out); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 5: out = sub8(cpu, al, imm, 0); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 6: out = al ^ imm; logic8(cpu, out); cpu->regs.ax = (cpu->regs.ax & 0xFF00) | out; break;
            case 7: (void) sub8(cpu, al, imm, 0); break;
            }
        }
        else if (op == 0x05 || op == 0x0D || op == 0x15 || op == 0x1D || op == 0x25 || op == 0x2D || op == 0x35 || op == 0x3D) {
            uint16_t imm = fetch16(cpu);
            uint16_t ax = cpu->regs.ax;
            switch ((op >> 3) & 7) {
            case 0: cpu->regs.ax = add16(cpu, ax, imm, 0); break;
            case 1: cpu->regs.ax = ax | imm; logic16(cpu, cpu->regs.ax); break;
            case 2: cpu->regs.ax = add16(cpu, ax, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); break;
            case 3: cpu->regs.ax = sub16(cpu, ax, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); break;
            case 4: cpu->regs.ax = ax & imm; logic16(cpu, cpu->regs.ax); break;
            case 5: cpu->regs.ax = sub16(cpu, ax, imm, 0); break;
            case 6: cpu->regs.ax = ax ^ imm; logic16(cpu, cpu->regs.ax); break;
            case 7: (void) sub16(cpu, ax, imm, 0); break;
            }
        }
        else if (op == 0x88 || op == 0x8A || op == 0x00 || op == 0x02 || op == 0x08 || op == 0x0A ||
                 op == 0x10 || op == 0x12 || op == 0x18 || op == 0x1A || op == 0x20 || op == 0x22 ||
                 op == 0x28 || op == 0x2A || op == 0x30 || op == 0x32 || op == 0x38 || op == 0x3A) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            uint8_t src = (op & 2) ? read_rm8(cpu, rm) : reg8_get(cpu, m.reg);
            uint8_t dst = (op & 2) ? reg8_get(cpu, m.reg) : read_rm8(cpu, rm);
            uint8_t out = dst;
            if ((op & 0xFC) != 0x88) {
                switch ((op >> 3) & 7) {
                case 0: out = add8(cpu, dst, src, 0); break;
                case 1: out = dst | src; logic8(cpu, out); break;
                case 2: out = add8(cpu, dst, src, (cpu->regs.flags & FLAG_CF) ? 1 : 0); break;
                case 3: out = sub8(cpu, dst, src, (cpu->regs.flags & FLAG_CF) ? 1 : 0); break;
                case 4: out = dst & src; logic8(cpu, out); break;
                case 5: out = sub8(cpu, dst, src, 0); break;
                case 6: out = dst ^ src; logic8(cpu, out); break;
                case 7: out = sub8(cpu, dst, src, 0); break;
                }
            }
            if ((op & 0xFC) == 0x88) {
                if (op & 2) reg8_set(cpu, m.reg, src);
                else write_rm8(cpu, rm, src);
            } else if (((op >> 3) & 7) != 7) {
                if (op & 2) reg8_set(cpu, m.reg, out);
                else write_rm8(cpu, rm, out);
            }
        }
        else if (op == 0x84 || op == 0x86) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            if (op == 0x84)
                logic8(cpu, read_rm8(cpu, rm) & reg8_get(cpu, m.reg));
            else
                xchg8(cpu, rm, m.reg);
        }
        else if (op == 0x89 || op == 0x8B || op == 0x01 || op == 0x03 || op == 0x09 || op == 0x0B ||
                 op == 0x11 || op == 0x13 || op == 0x19 || op == 0x1B || op == 0x21 || op == 0x23 ||
                 op == 0x29 || op == 0x2B || op == 0x31 || op == 0x33 || op == 0x39 || op == 0x3B) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            uint16_t src = (op & 2) ? read_rm16(cpu, rm) : *reg16_ptr(cpu, m.reg);
            uint16_t dst = (op & 2) ? *reg16_ptr(cpu, m.reg) : read_rm16(cpu, rm);
            uint16_t out = dst;
            if ((op & 0xFD) != 0x89) {
                switch ((op >> 3) & 7) {
                case 0: out = add16(cpu, dst, src, 0); break;
                case 1: out = dst | src; logic16(cpu, out); break;
                case 2: out = add16(cpu, dst, src, (cpu->regs.flags & FLAG_CF) ? 1 : 0); break;
                case 3: out = sub16(cpu, dst, src, (cpu->regs.flags & FLAG_CF) ? 1 : 0); break;
                case 4: out = dst & src; logic16(cpu, out); break;
                case 5: out = sub16(cpu, dst, src, 0); break;
                case 6: out = dst ^ src; logic16(cpu, out); break;
                case 7: out = sub16(cpu, dst, src, 0); break;
                }
            }
            if ((op & 0xFD) == 0x89) {
                if (op & 2) *reg16_ptr(cpu, m.reg) = src;
                else write_rm16(cpu, rm, src);
            } else if (((op >> 3) & 7) != 7) {
                if (op & 2) *reg16_ptr(cpu, m.reg) = out;
                else write_rm16(cpu, rm, out);
            }
        }
        else if (op == 0x85 || op == 0x87) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            if (op == 0x85)
                logic16(cpu, read_rm16(cpu, rm) & *reg16_ptr(cpu, m.reg));
            else
                xchg16(cpu, rm, m.reg);
        }
        else if (op == 0x8C || op == 0x8E) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            if (op == 0x8C)
                write_rm16(cpu, rm, seg_read(cpu, m.reg));
            else
                seg_write(cpu, m.reg, read_rm16(cpu, rm));
        }
        else if (op == 0x8D) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            *reg16_ptr(cpu, m.reg) = rm.off;
        }
        else if (op == 0x8F) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            write_rm16(cpu, rm, pop16(cpu));
        }
        else if (op == 0x80 || op == 0x82) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            uint16_t imm = fetch8(cpu);
            uint8_t dst = read_rm8(cpu, rm);
            uint8_t out = dst;
            switch (m.reg) {
            case 0: out = add8(cpu, dst, (uint8_t) imm, 0); write_rm8(cpu, rm, out); break;
            case 1: out = dst | (uint8_t) imm; logic8(cpu, out); write_rm8(cpu, rm, out); break;
            case 2: out = add8(cpu, dst, (uint8_t) imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); write_rm8(cpu, rm, out); break;
            case 3: out = sub8(cpu, dst, (uint8_t) imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); write_rm8(cpu, rm, out); break;
            case 4: out = dst & (uint8_t) imm; logic8(cpu, out); write_rm8(cpu, rm, out); break;
            case 5: out = sub8(cpu, dst, (uint8_t) imm, 0); write_rm8(cpu, rm, out); break;
            case 6: out = dst ^ (uint8_t) imm; logic8(cpu, out); write_rm8(cpu, rm, out); break;
            case 7: (void) sub8(cpu, dst, (uint8_t) imm, 0); break;
            }
        }
        else if (op == 0x81) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            uint16_t imm = fetch16(cpu);
            uint16_t dst = read_rm16(cpu, rm);
            uint16_t out = dst;
            switch (m.reg) {
            case 0: out = add16(cpu, dst, imm, 0); write_rm16(cpu, rm, out); break;
            case 1: out = dst | imm; logic16(cpu, out); write_rm16(cpu, rm, out); break;
            case 2: out = add16(cpu, dst, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); write_rm16(cpu, rm, out); break;
            case 3: out = sub16(cpu, dst, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); write_rm16(cpu, rm, out); break;
            case 4: out = dst & imm; logic16(cpu, out); write_rm16(cpu, rm, out); break;
            case 5: out = sub16(cpu, dst, imm, 0); write_rm16(cpu, rm, out); break;
            case 6: out = dst ^ imm; logic16(cpu, out); write_rm16(cpu, rm, out); break;
            case 7: (void) sub16(cpu, dst, imm, 0); break;
            }
        }
        else if (op == 0x83) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            uint16_t imm = (uint16_t) (int16_t) (int8_t) fetch8(cpu);
            uint16_t dst = read_rm16(cpu, rm);
            uint16_t out = dst;
            switch (m.reg) {
            case 0: out = add16(cpu, dst, imm, 0); write_rm16(cpu, rm, out); break;
            case 1: out = dst | imm; logic16(cpu, out); write_rm16(cpu, rm, out); break;
            case 2: out = add16(cpu, dst, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); write_rm16(cpu, rm, out); break;
            case 3: out = sub16(cpu, dst, imm, (cpu->regs.flags & FLAG_CF) ? 1 : 0); write_rm16(cpu, rm, out); break;
            case 4: out = dst & imm; logic16(cpu, out); write_rm16(cpu, rm, out); break;
            case 5: out = sub16(cpu, dst, imm, 0); write_rm16(cpu, rm, out); break;
            case 6: out = dst ^ imm; logic16(cpu, out); write_rm16(cpu, rm, out); break;
            case 7: (void) sub16(cpu, dst, imm, 0); break;
            }
        }
        else if (op == 0xC6 || op == 0xC7) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            if (op == 0xC6)
                write_rm8(cpu, rm, fetch8(cpu));
            else
                write_rm16(cpu, rm, fetch16(cpu));
        }
        else if (op == 0xC4 || op == 0xC5) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            uint16_t offset;
            uint16_t segment;
            if (rm.is_reg) {
                fprintf(stderr, "cpu8086: invalid %s with register operand at %04x:%04x\n",
                        op == 0xC4 ? "les" : "lds", cpu->regs.cs, (uint16_t) (cpu->regs.ip - 2));
                return 0;
            }
            offset = mem_read16(cpu, rm.seg, rm.off);
            segment = mem_read16(cpu, rm.seg, (uint16_t) (rm.off + 2));
            *reg16_ptr(cpu, m.reg) = offset;
            if (op == 0xC4)
                cpu->regs.es = segment;
            else
                cpu->regs.ds = segment;
        }
        else if (op == 0xA0) cpu->regs.ax = (cpu->regs.ax & 0xFF00) | mem_read8(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, fetch16(cpu));
        else if (op == 0xA1) cpu->regs.ax = mem_read16(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, fetch16(cpu));
        else if (op == 0xA2) mem_write8(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, fetch16(cpu), (uint8_t) cpu->regs.ax);
        else if (op == 0xA3) mem_write16(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, fetch16(cpu), cpu->regs.ax);
        else if (op == 0xA4 || op == 0xA5 || op == 0xA6 || op == 0xA7 ||
                 op == 0xAA || op == 0xAB || op == 0xAC || op == 0xAD ||
                 op == 0xAE || op == 0xAF) {
            int size = (op & 1) ? 2 : 1;
            uint16_t count = cpu->rep_prefix ? cpu->regs.cx : 1;
            while (count-- != 0) {
                if (op == 0xA4) mem_write8(cpu, cpu->regs.es, cpu->regs.di, mem_read8(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, cpu->regs.si));
                else if (op == 0xA5) mem_write16(cpu, cpu->regs.es, cpu->regs.di, mem_read16(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, cpu->regs.si));
                else if (op == 0xA6) sub8(cpu,
                    mem_read8(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, cpu->regs.si),
                    mem_read8(cpu, cpu->regs.es, cpu->regs.di), 0);
                else if (op == 0xA7) sub16(cpu,
                    mem_read16(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, cpu->regs.si),
                    mem_read16(cpu, cpu->regs.es, cpu->regs.di), 0);
                else if (op == 0xAA) mem_write8(cpu, cpu->regs.es, cpu->regs.di, (uint8_t) cpu->regs.ax);
                else if (op == 0xAB) mem_write16(cpu, cpu->regs.es, cpu->regs.di, cpu->regs.ax);
                else if (op == 0xAC) reg8_set(cpu, 0, mem_read8(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, cpu->regs.si));
                else if (op == 0xAD) cpu->regs.ax = mem_read16(cpu, cpu->has_seg_override ? cpu->seg_override : cpu->regs.ds, cpu->regs.si);
                else if (op == 0xAE) sub8(cpu, (uint8_t) cpu->regs.ax, mem_read8(cpu, cpu->regs.es, cpu->regs.di), 0);
                else if (op == 0xAF) sub16(cpu, cpu->regs.ax, mem_read16(cpu, cpu->regs.es, cpu->regs.di), 0);
                if (op == 0xA4 || op == 0xA5 || op == 0xA6 || op == 0xA7 || op == 0xAC || op == 0xAD)
                    step_string_index(cpu, &cpu->regs.si, size);
                if (op == 0xA4 || op == 0xA5 || op == 0xA6 || op == 0xA7 || op == 0xAA || op == 0xAB || op == 0xAE || op == 0xAF)
                    step_string_index(cpu, &cpu->regs.di, size);
                if (cpu->rep_prefix) cpu->regs.cx--;
                if (!cpu->rep_prefix) break;
                if ((cpu->rep_prefix == 0xF3 && (op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF) && !(cpu->regs.flags & FLAG_ZF)) ||
                    (cpu->rep_prefix == 0xF2 && (op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF) && (cpu->regs.flags & FLAG_ZF)))
                    break;
            }
        }
        else if (op == 0xE4) reg8_set(cpu, 0, cpu->io_read8(cpu->io_ctx, fetch8(cpu)));
        else if (op == 0xE5) { uint16_t port = fetch8(cpu); cpu->regs.ax = cpu->io_read8(cpu->io_ctx, port) | (cpu->io_read8(cpu->io_ctx, (uint16_t) (port + 1)) << 8); }
        else if (op == 0xEC) reg8_set(cpu, 0, cpu->io_read8(cpu->io_ctx, cpu->regs.dx));
        else if (op == 0xED) cpu->regs.ax = cpu->io_read8(cpu->io_ctx, cpu->regs.dx) | (cpu->io_read8(cpu->io_ctx, (uint16_t) (cpu->regs.dx + 1)) << 8);
        else if (op == 0xE6) cpu->io_write8(cpu->io_ctx, fetch8(cpu), (uint8_t) cpu->regs.ax);
        else if (op == 0xE7) { uint16_t port = fetch8(cpu); cpu->io_write8(cpu->io_ctx, port, (uint8_t) cpu->regs.ax); cpu->io_write8(cpu->io_ctx, (uint16_t) (port + 1), (uint8_t) (cpu->regs.ax >> 8)); }
        else if (op == 0xEE) cpu->io_write8(cpu->io_ctx, cpu->regs.dx, (uint8_t) cpu->regs.ax);
        else if (op == 0xEF) { cpu->io_write8(cpu->io_ctx, cpu->regs.dx, (uint8_t) cpu->regs.ax); cpu->io_write8(cpu->io_ctx, (uint16_t) (cpu->regs.dx + 1), (uint8_t) (cpu->regs.ax >> 8)); }
        else if (op == 0xE0 || op == 0xE1 || op == 0xE2 || op == 0xE3) {
            int8_t rel = (int8_t) fetch8(cpu);
            uint16_t next_ip = cpu->regs.ip;
            if (op != 0xE3) cpu->regs.cx--;
            if ((op == 0xE0 && cpu->regs.cx && !(cpu->regs.flags & FLAG_ZF)) ||
                (op == 0xE1 && cpu->regs.cx && (cpu->regs.flags & FLAG_ZF)) ||
                (op == 0xE2 && cpu->regs.cx) ||
                (op == 0xE3 && cpu->regs.cx == 0))
                cpu->regs.ip = (uint16_t) (next_ip + rel);
        }
        else if (op == 0xFE || op == 0xFF) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            if (op == 0xFE) {
                uint8_t v = read_rm8(cpu, rm);
                if (m.reg == 0) write_rm8(cpu, rm, inc8(cpu, v));
                else if (m.reg == 1) write_rm8(cpu, rm, dec8(cpu, v));
                else { fprintf(stderr, "cpu8086: unsupported FE /%u\n", m.reg); return 0; }
            } else {
                uint16_t v = read_rm16(cpu, rm);
                switch (m.reg) {
                case 0: write_rm16(cpu, rm, inc16(cpu, v)); break;
                case 1: write_rm16(cpu, rm, dec16(cpu, v)); break;
                case 2: push16(cpu, cpu->regs.ip); cpu->regs.ip = v; break;
                case 3: push16(cpu, cpu->regs.cs); push16(cpu, cpu->regs.ip); cpu->regs.ip = v; cpu->regs.cs = mem_read16(cpu, rm.seg, (uint16_t) (rm.off + 2)); break;
                case 4: cpu->regs.ip = v; break;
                case 5: cpu->regs.ip = v; cpu->regs.cs = mem_read16(cpu, rm.seg, (uint16_t) (rm.off + 2)); break;
                case 6: push16(cpu, (rm.is_reg && rm.reg_index == REG_SP) ? (uint16_t) (cpu->regs.sp - 2) : v); break;
                case 7: push16(cpu, (rm.is_reg && rm.reg_index == REG_SP) ? (uint16_t) (cpu->regs.sp - 2) : v); break;
                default: fprintf(stderr, "cpu8086: unsupported FF /%u\n", m.reg); return 0;
                }
            }
        }
        else if (op == 0xD0 || op == 0xD1 || op == 0xD2 || op == 0xD3) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);
            unsigned count;

            if (op == 0xD0 || op == 0xD1)
                count = 1;
            else
                count = (unsigned) (cpu->regs.cx & 0x00FF);

            if ((op & 1) == 0) {
                uint8_t v = read_rm8(cpu, rm);
                if (m.reg == 6) {
                    if (count != 0)
                        write_rm8(cpu, rm, 0xFF);
                } else {
                    write_rm8(cpu, rm, shift_rotate8(cpu, v, m.reg, count));
                }
            } else {
                uint16_t v = read_rm16(cpu, rm);
                if (m.reg == 6) {
                    if (count != 0)
                        write_rm16(cpu, rm, 0xFFFF);
                } else {
                    write_rm16(cpu, rm, shift_rotate16(cpu, v, m.reg, count));
                }
            }
        }
        else if (op == 0xF6 || op == 0xF7) {
            modrm_t m = decode_modrm(cpu);
            operand_ref_t rm = decode_rm_ref(cpu, m);

            if (op == 0xF6) {
                uint8_t v = read_rm8(cpu, rm);
                switch (m.reg) {
                case 0:
                case 1:
                    logic8(cpu, (uint8_t) (v & fetch8(cpu)));
                    break;
                case 2:
                    write_rm8(cpu, rm, (uint8_t) ~v);
                    break;
                case 3:
                    write_rm8(cpu, rm, sub8(cpu, 0, v, 0));
                    break;
                case 4: {
                    uint16_t prod = (uint16_t) ((cpu->regs.ax & 0x00FF) * v);
                    cpu->regs.ax = prod;
                    set_flag(cpu, FLAG_CF, (prod & 0xFF00) != 0);
                    set_flag(cpu, FLAG_OF, (prod & 0xFF00) != 0);
                    break;
                }
                case 5: {
                    int16_t prod = (int16_t) ((int8_t) (cpu->regs.ax & 0x00FF) * (int8_t) v);
                    if (cpu->rep_prefix)
                        prod = (int16_t) -prod;
                    cpu->regs.ax = (uint16_t) prod;
                    set_flag(cpu, FLAG_CF, prod < -128 || prod > 127);
                    set_flag(cpu, FLAG_OF, prod < -128 || prod > 127);
                    break;
                }
                case 6: {
                    uint16_t dividend = cpu->regs.ax;
                    if (v == 0) {
                        do_divide_error(cpu);
                        break;
                    }
                    if ((dividend / v) > 0xFF) {
                        do_divide_error(cpu);
                        break;
                    }
                    reg8_set(cpu, 0, (uint8_t) (dividend / v));
                    reg8_set(cpu, 4, (uint8_t) (dividend % v));
                    break;
                }
                case 7: {
                    int16_t dividend = (int16_t) cpu->regs.ax;
                    int8_t divisor = (int8_t) v;
                    int16_t q, r;
                    if (divisor == 0) {
                        do_divide_error(cpu);
                        break;
                    }
                    q = (int16_t) (dividend / divisor);
                    r = (int16_t) (dividend % divisor);
                    if (cpu->rep_prefix)
                        q = (int16_t) -q;
                    if (q <= -128 || q > 127) {
                        do_divide_error(cpu);
                        break;
                    }
                    reg8_set(cpu, 0, (uint8_t) (int8_t) q);
                    reg8_set(cpu, 4, (uint8_t) (int8_t) r);
                    break;
                }
                }
            } else {
                uint16_t v = read_rm16(cpu, rm);
                switch (m.reg) {
                case 0:
                case 1:
                    logic16(cpu, (uint16_t) (v & fetch16(cpu)));
                    break;
                case 2:
                    write_rm16(cpu, rm, (uint16_t) ~v);
                    break;
                case 3:
                    write_rm16(cpu, rm, sub16(cpu, 0, v, 0));
                    break;
                case 4: {
                    uint32_t prod = (uint32_t) cpu->regs.ax * v;
                    cpu->regs.ax = (uint16_t) prod;
                    cpu->regs.dx = (uint16_t) (prod >> 16);
                    set_flag(cpu, FLAG_CF, cpu->regs.dx != 0);
                    set_flag(cpu, FLAG_OF, cpu->regs.dx != 0);
                    break;
                }
                case 5: {
                    int32_t prod = (int32_t) (int16_t) cpu->regs.ax * (int32_t) (int16_t) v;
                    if (cpu->rep_prefix)
                        prod = -prod;
                    cpu->regs.ax = (uint16_t) prod;
                    cpu->regs.dx = (uint16_t) ((uint32_t) prod >> 16);
                    set_flag(cpu, FLAG_CF, prod < -32768 || prod > 32767);
                    set_flag(cpu, FLAG_OF, prod < -32768 || prod > 32767);
                    break;
                }
                case 6: {
                    uint32_t dividend = ((uint32_t) cpu->regs.dx << 16) | cpu->regs.ax;
                    if (v == 0) {
                        do_divide_error(cpu);
                        break;
                    }
                    if ((dividend / v) > 0xFFFF) {
                        do_divide_error(cpu);
                        break;
                    }
                    cpu->regs.ax = (uint16_t) (dividend / v);
                    cpu->regs.dx = (uint16_t) (dividend % v);
                    break;
                }
                case 7: {
                    int32_t dividend = ((int32_t) (int16_t) cpu->regs.dx << 16) | cpu->regs.ax;
                    int16_t divisor = (int16_t) v;
                    int32_t q, r;
                    if (divisor == 0) {
                        do_divide_error(cpu);
                        break;
                    }
                    q = dividend / divisor;
                    r = dividend % divisor;
                    if (cpu->rep_prefix)
                        q = -q;
                    if (q <= -32768 || q > 32767) {
                        do_divide_error(cpu);
                        break;
                    }
                    cpu->regs.ax = (uint16_t) (int16_t) q;
                    cpu->regs.dx = (uint16_t) (int16_t) r;
                    break;
                }
                }
            }
        }
        else {
            fprintf(stderr, "cpu8086: unsupported opcode %02x at %04x:%04x\n",
                op, cpu->regs.cs, (uint16_t) (cpu->regs.ip - 1));
            return 0;
        }
        break;
    }

    return 1;
}
