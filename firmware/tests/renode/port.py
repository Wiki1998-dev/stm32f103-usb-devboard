# GPIO port with pull resistors. Three extra registers describe the board:
# 0x3F0 external pull-ups, 0x3F4 external pull-downs, 0x3F8 pins that are
# connected with each other (a solder bridge).
CRL, CRH, IDR, ODR, BSRR, BRR = 0x00, 0x04, 0x08, 0x0C, 0x10, 0x14
UPS, DOWNS, BRIDGE = 0x3F0, 0x3F4, 0x3F8


def levels(regs):
    low, high, weak_high = 0, 0, 0
    for pin in range(16):
        bit = 1 << pin
        config = (regs.get(CRL if pin < 8 else CRH, 0x44444444) >> (4 * (pin % 8))) & 15
        out = regs.get(ODR, 0) & bit
        if config & 3 and not config & 8:  # general purpose output
            if not out:
                low |= bit
            elif not config & 4:  # not open drain
                high |= bit
        elif config == 8 and out:
            weak_high |= bit
    bridge = regs.get(BRIDGE, 0)
    if low & bridge:
        low |= bridge
    elif high & bridge:
        high |= bridge
    pulled = (weak_high | regs.get(UPS, 0)) & ~regs.get(DOWNS, 0)
    return (high | pulled) & ~low


if request.isInit:
    regs = {CRL: 0x44444444, CRH: 0x44444444}
elif request.isRead:
    request.value = levels(regs) if request.offset == IDR else regs.get(request.offset, 0)
elif request.offset == BSRR:
    regs[ODR] = (regs.get(ODR, 0) & ~(request.value >> 16)) | (request.value & 0xFFFF)
elif request.offset == BRR:
    regs[ODR] = regs.get(ODR, 0) & ~request.value
else:
    regs[request.offset] = request.value
