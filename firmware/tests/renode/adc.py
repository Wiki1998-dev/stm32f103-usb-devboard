# Converts instantly: 1.20 V reference and 25 degrees at 3.30 V supply.
SR, CR2, SQR3, DR = 0x00, 0x08, 0x34, 0x4C

if request.isInit:
    regs = {}
elif request.isRead:
    value = regs.get(request.offset, 0)
    if request.offset == DR:
        value = 1489 if regs.get(SQR3, 0) == 17 else 1774
        regs[SR] = 0
    request.value = value
else:
    value = request.value
    if request.offset == CR2:
        if value & (1 << 22):
            regs[SR] = 2
        value &= ~((1 << 22) | (1 << 3) | (1 << 2))
    regs[request.offset] = value
