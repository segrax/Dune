/* Record protocol of check_simcall.py, shared by the direct-call probes.
   Include after sim_state.h (put, block). */
#ifndef SIMCALL_PROTO_H
#define SIMCALL_PROTO_H
enum { AX, BX, CX, DX, SI, DI, BP, DS, ES, CF = 0x20, ZF, MEM = 0x40, DATA };

/* MEM entries name a DS word: mask holds its offset. DATA entries hold
   value bytes at a linear address. */
typedef struct { uint8_t code; uint16_t value, mask; const uint8_t *data; uint32_t address; } Reg;


static void put_word(unsigned value)
{
    putchar(value & 255);
    putchar(value >> 8 & 255);
}

static void put_data(const Reg *r)
{
    put_word(r->value);
    put(&r->address, 4);
    put(r->data, r->value);
}

static void begin(uint32_t entry, unsigned n, const Reg *regs)
{
    putchar(1);
    put(&entry, 4);
    putchar((int)n);
    for (unsigned i = 0; i < n; ++i) {
        putchar(regs[i].code);
        if (regs[i].code == DATA) {
            put_data(&regs[i]);
            continue;
        }
        put_word(regs[i].value);
        if (regs[i].code == MEM)
            put_word(regs[i].mask);
    }
    block();
}

static void end(unsigned n, const Reg *checks)
{
    block();
    putchar((int)n);
    for (unsigned i = 0; i < n; ++i) {
        putchar(checks[i].code);
        if (checks[i].code == DATA) {
            put_data(&checks[i]);
            continue;
        }
        if (checks[i].code == MEM) {
            put_word(checks[i].mask);
            put_word(checks[i].value);
            put_word(0xffff);
            continue;
        }
        put_word(checks[i].value);
        put_word(checks[i].mask);
    }
}
#endif
