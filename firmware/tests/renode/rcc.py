# Clock controller: the ready flags follow the enable bits. Bit 0 of the extra
# register at 0x3F0 simulates a crystal that does not start.
CR, CFGR, CSR, BROKEN = 0x00, 0x04, 0x24, 0x3F0

if request.isInit:
    regs = {CR: 0x83, CSR: 0x0C000000}
elif request.isRead:
    value = regs.get(request.offset, 0)
    if request.offset == CR:
        crystal = (value & (1 << 16)) and not regs.get(BROKEN, 0)
        value = (value & ~0x02020000) | (0x00020000 if crystal else 0)
        value |= 0x02000000 if value & (1 << 24) else 0
    elif request.offset == CFGR:
        value = (value & ~0xC) | ((value & 3) << 2)
    request.value = value
else:
    value = request.value
    if request.offset == CSR and value & (1 << 24):
        value = 0
    regs[request.offset] = value
