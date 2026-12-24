#!/usr/bin/env python3
"""Minimal MSP430 (MSP430F149) recursive-descent disassembler for raw firmware images.

usage: msp430dis.py image.bin base_hex [extra_entry_hex ...] > out.asm
"""
import struct, sys

SFR = {
    0x00:'IE1',0x01:'IE2',0x02:'IFG1',0x03:'IFG2',0x04:'ME1',0x05:'ME2',
    0x18:'P3IN',0x19:'P3OUT',0x1A:'P3DIR',0x1B:'P3SEL',
    0x1C:'P4IN',0x1D:'P4OUT',0x1E:'P4DIR',0x1F:'P4SEL',
    0x20:'P1IN',0x21:'P1OUT',0x22:'P1DIR',0x23:'P1IFG',0x24:'P1IES',0x25:'P1IE',0x26:'P1SEL',
    0x28:'P2IN',0x29:'P2OUT',0x2A:'P2DIR',0x2B:'P2IFG',0x2C:'P2IES',0x2D:'P2IE',0x2E:'P2SEL',
    0x30:'P5IN',0x31:'P5OUT',0x32:'P5DIR',0x33:'P5SEL',
    0x34:'P6IN',0x35:'P6OUT',0x36:'P6DIR',0x37:'P6SEL',
    0x56:'DCOCTL',0x57:'BCSCTL1',0x58:'BCSCTL2',
    0x59:'CACTL1',0x5A:'CACTL2',0x5B:'CAPD',
    0x70:'U0CTL',0x71:'U0TCTL',0x72:'U0RCTL',0x73:'U0MCTL',0x74:'U0BR0',0x75:'U0BR1',0x76:'U0RXBUF',0x77:'U0TXBUF',
    0x78:'U1CTL',0x79:'U1TCTL',0x7A:'U1RCTL',0x7B:'U1MCTL',0x7C:'U1BR0',0x7D:'U1BR1',0x7E:'U1RXBUF',0x7F:'U1TXBUF',
    0x11E:'TBIV',0x120:'WDTCTL',0x128:'FCTL1',0x12A:'FCTL2',0x12C:'FCTL3',0x12E:'TAIV',
    0x130:'MPY',0x132:'MPYS',0x134:'MAC',0x136:'MACS',0x138:'OP2',0x13A:'RESLO',0x13C:'RESHI',0x13E:'SUMEXT',
    0x160:'TACTL',0x162:'TACCTL0',0x164:'TACCTL1',0x166:'TACCTL2',0x170:'TAR',
    0x172:'TACCR0',0x174:'TACCR1',0x176:'TACCR2',
    0x180:'TBCTL',0x190:'TBR',0x1A0:'ADC12CTL0',0x1A2:'ADC12CTL1',0x1A4:'ADC12IFG',0x1A6:'ADC12IE',0x1A8:'ADC12IV',
}
for i in range(7):
    SFR[0x182+2*i] = 'TBCCTL%d' % i
    SFR[0x192+2*i] = 'TBCCR%d' % i
for i in range(16):
    SFR[0x80+i] = 'ADC12MCTL%d' % i
    SFR[0x140+2*i] = 'ADC12MEM%d' % i

VEC = ['DMA/unused','PORT2','USART1TX','USART1RX','PORT1','TIMERA1','TIMERA0','ADC12',
       'USART0TX','USART0RX','WDT','COMPA','TIMERB1','TIMERB0','NMI','RESET']

F1 = {4:'mov',5:'add',6:'addc',7:'subc',8:'sub',9:'cmp',0xA:'dadd',0xB:'bit',0xC:'bic',0xD:'bis',0xE:'xor',0xF:'and'}
F2 = ['rrc','swpb','rra','sxt','push','call','reti','?']
JMP = ['jne','jeq','jnc','jc','jn','jge','jl','jmp']
REG = ['pc','sp','sr','cg'] + ['r%d' % i for i in range(4, 16)]


GAPFILL = None


def sym(a):
    return SFR.get(a, '0x%04x' % a)


class Img:
    def __init__(self, data, base):
        self.d, self.base = data, base

    def ok(self, a):
        return self.base <= a < self.base + len(self.d) - 1

    def w(self, a):
        o = a - self.base
        return struct.unpack_from('<H', self.d, o)[0]


def src_op(img, pc, reg, As, bw):
    """returns (text, new_pc, info) info=('abs',addr)|('imm',val)|None"""
    if reg == 3:  # constant generator
        return ('#%d' % [0, 1, 2, -1][As], pc, ('imm', [0, 1, 2, 0xFFFF][As]))
    if reg == 2 and As == 2:
        return ('#4', pc, ('imm', 4))
    if reg == 2 and As == 3:
        return ('#8', pc, ('imm', 8))
    if As == 0:
        return (REG[reg], pc, None)
    if As == 1:
        x = img.w(pc)
        if reg == 0:
            a = (pc + x) & 0xFFFF
            return (sym(a), pc + 2, ('abs', a))
        if reg == 2:
            return ('&' + sym(x), pc + 2, ('abs', x))
        return ('0x%x(%s)' % (x, REG[reg]), pc + 2, None)
    if As == 2:
        return ('@' + REG[reg], pc, None)
    if reg == 0:
        x = img.w(pc)
        return ('#0x%04x' % x, pc + 2, ('imm', x))
    return ('@%s+' % REG[reg], pc, None)


def dst_op(img, pc, reg, Ad):
    if Ad == 0:
        return (REG[reg], pc, None)
    x = img.w(pc)
    if reg == 0:
        a = (pc + x) & 0xFFFF
        return (sym(a), pc + 2, ('abs', a))
    if reg == 2:
        return ('&' + sym(x), pc + 2, ('abs', x))
    return ('0x%x(%s)' % (x, REG[reg]), pc + 2, None)


def decode(img, pc):
    """returns (text, length, flow) flow: ('call',t)|('jmp',t)|('cjmp',t)|('ret',)|('ijmp',)|None, plus access list"""
    op = img.w(pc)
    p = pc + 2
    acc = []
    if (op >> 12) >= 4:
        o = op >> 12; sr = (op >> 8) & 15; Ad = (op >> 7) & 1; bw = (op >> 6) & 1; As = (op >> 4) & 3; dr = op & 15
        s, p, si = src_op(img, p, sr, As, bw)
        d, p, di = dst_op(img, p, dr, Ad)
        m = F1[o] + ('.b' if bw else '')
        if si and si[0] == 'abs': acc.append(('r', si[1]))
        if di and di[0] == 'abs': acc.append(('w' if o not in (9, 0xB) else 'r', di[1], m, si))
        flow = None
        # emulated instructions
        if o == 4 and dr == 0 and Ad == 0:
            if sr == 1 and As == 3:
                return ('ret', p - pc, ('ret',), acc)
            if si and si[0] == 'imm':
                return ('br #0x%04x' % si[1], p - pc, ('jmp', si[1]), acc)
            return ('br %s' % s, p - pc, ('ijmp',), acc)
        if dr == 0 and Ad == 0 and o != 9 and o != 0xB:
            flow = ('ijmp',)
        return ('%s %s, %s' % (m, s, d), p - pc, flow, acc)
    if (op >> 10) == 4:  # 0x1000-0x13ff
        o = (op >> 7) & 7; bw = (op >> 6) & 1; As = (op >> 4) & 3; r = op & 15
        if o == 6:
            return ('reti', 2, ('ret',), acc)
        s, p, si = src_op(img, p, r, As, bw)
        if si and si[0] == 'abs': acc.append(('r', si[1]))
        m = F2[o] + ('.b' if bw else '')
        if o == 5:
            if si and si[0] == 'imm':
                return ('call #0x%04x' % si[1], p - pc, ('call', si[1]), acc)
            return ('call %s' % s, p - pc, None, acc)
        return ('%s %s' % (m, s), p - pc, None, acc)
    if (op >> 13) == 1:
        c = (op >> 10) & 7; off = op & 0x3FF
        if off & 0x200: off -= 0x400
        t = (pc + 2 + 2 * off) & 0xFFFF
        return ('%s 0x%04x' % (JMP[c], t), 2, ('jmp', t) if c == 7 else ('cjmp', t), acc)
    return ('.word 0x%04x' % op, 2, ('ret',), acc)


def main():
    data = open(sys.argv[1], 'rb').read()
    base = int(sys.argv[2], 16)
    img = Img(data, base)
    end = base + len(data)
    entries = {}
    nvec = 0
    if end in (0xFFFE, 0x10000):
        nvec = (min(end, 0xFFFE) - 0xFFE0) // 2
        for i in range(nvec):
            v = img.w(0xFFE0 + 2 * i)
            if v != 0xFFFF and img.ok(v):
                entries[v] = 'isr_' + VEC[i]
    global GAPFILL
    for e in sys.argv[3:]:
        if e.startswith('gap='):
            lo, hi = e[4:].split('-')
            GAPFILL = (int(lo, 16), int(hi, 16))
            continue
        entries[int(e, 16)] = 'entry_%s' % e
    funcs = dict(entries)
    code = {}
    work = list(entries)
    labels = set()
    code_lo = base
    harvested = set()
    while True:
        _explore(img, code, funcs, labels, work)
        # harvest code pointers loaded as immediates (mov #addr, rN ; call rN / br rN / tables)
        new = []
        for pc, (txt, ln, acc) in code.items():
            if txt.startswith(('mov #0x', 'push #0x')):
                try:
                    v = int(txt.split('#0x')[1][:4], 16)
                except ValueError:
                    continue
                if code_lo <= v < 0xFFE0 and v % 2 == 0 and v not in code and v not in harvested and _plausible(img, v):
                    harvested.add(v); new.append(v)
        if not new and GAPFILL:
            # code that directly follows a terminal instruction (ret/br/jmp) and was never reached
            lo, hi = GAPFILL
            for pc in sorted(code):
                txt, ln, acc = code[pc]
                nxt = pc + ln
                if (txt == 'ret' or txt == 'reti' or txt.startswith(('br ', 'jmp '))) and lo <= nxt < hi:
                    # skip padding words
                    while lo <= nxt < hi and img.w(nxt) in (0x0000, 0xFFFF, 0x4303):
                        nxt += 2
                    if nxt < hi and nxt not in code and nxt not in harvested and _plausible(img, nxt):
                        harvested.add(nxt); new.append(nxt)
            for v in new:
                funcs.setdefault(v, 'gap_%04x' % v)
        if not new:
            break
        for v in new:
            funcs.setdefault(v, 'ptr_%04x' % v)
        work.extend(new)
    _emit(img, sys.argv[1], base, data, code, funcs, labels, nvec)


def _plausible(img, a):
    """heuristic: target looks like code (decodes 4 insns without .word, not all-zero / all-ff)"""
    pc = a
    for _ in range(4):
        if not img.ok(pc):
            return False
        w = img.w(pc)
        if w in (0x0000, 0xFFFF):
            return False
        try:
            txt, ln, flow, acc = decode(img, pc)
        except struct.error:
            return False
        if txt.startswith('.word'):
            return False
        if flow and flow[0] in ('ret', 'jmp', 'ijmp'):
            return True
        pc += ln
    return True


def _explore(img, code, funcs, labels, work):
    while work:
        pc = work.pop()
        while img.ok(pc) and pc not in code and pc < 0xFFE0:
            try:
                txt, ln, flow, acc = decode(img, pc)
            except struct.error:
                break
            code[pc] = (txt, ln, acc)
            if flow:
                if flow[0] == 'call' and img.ok(flow[1]):
                    funcs.setdefault(flow[1], 'sub_%04x' % flow[1]); work.append(flow[1])
                elif flow[0] in ('jmp', 'cjmp') and img.ok(flow[1]):
                    labels.add(flow[1]); work.append(flow[1])
                if flow[0] in ('jmp', 'ret', 'ijmp'):
                    break
            pc += ln


def _emit(img, name, base, data, code, funcs, labels, nvec):
    out = sys.stdout
    out.write('; image %s base 0x%04x len 0x%x, %d insns, %d funcs\n' % (name, base, len(data), len(code), len(funcs)))
    for i in range(nvec):
        out.write('; vector %-10s -> 0x%04x\n' % (VEC[i], img.w(0xFFE0 + 2 * i)))
    prev_end = None
    for pc in sorted(code):
        txt, ln, acc = code[pc]
        if prev_end is not None and pc != prev_end:
            out.write('\n')
        if pc in funcs:
            out.write('\n%s:\n' % funcs[pc])
        elif pc in labels:
            out.write('L_%04x:\n' % pc)
        raw = ' '.join('%04x' % img.w(pc + i) for i in range(0, ln, 2))
        out.write('  %04x: %-16s %s\n' % (pc, raw, txt))
        prev_end = pc + ln


if __name__ == '__main__':
    main()
