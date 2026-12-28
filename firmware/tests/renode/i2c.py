# I2C master peripheral after RM0008 with a register-based memory device at
# address 0x50. The bus moves on by one byte with every read of SR1, so a byte
# is always complete when the firmware looks, and clock stretching happens where
# the real peripheral does it: while ADDR is set, and in reception while both
# the data and the shift register are full.
#
# 0x3F0 counts violations of the protocol, 0x3F4 the bytes the device has sent
# in the last read: one too many means that the end was announced too late.
CR1, DR, SR1, SR2 = 0x00, 0x10, 0x14, 0x18
VIOLATIONS, SENT = 0x3F0, 0x3F4
START, STOP, ACK, POS, SWRST = 0x100, 0x200, 0x400, 0x800, 0x8000
SB, ADDR, BTF, RXNE, TXE, AF = 0x01, 0x02, 0x04, 0x40, 0x80, 0x400
ADDRESS = 0x50


class Bus(object):
    def __init__(self):
        self.memory = [(i * 7 + 3) & 0xFF for i in range(256)]
        self.pointer = 0
        self.regs = {}
        self.violations = 0
        self.sent = 0
        self.idle()

    def idle(self):
        self.phase = "idle"
        self.flags = 0
        self.received = []  # data register, then shift register
        self.device_sends = False
        self.last_acked = False
        self.first = True
        self.seen = 0

    def cr1(self, mask):
        return self.regs.get(CR1, 0) & mask

    def stop(self):
        if self.phase == "receive" and self.last_acked:
            self.violations += 1  # the device expects to send another byte
        kept = self.received
        self.idle()
        self.received = kept
        self.regs[CR1] &= ~STOP

    def step(self):
        if self.phase == "receive" and self.device_sends and len(self.received) < 2:
            self.received.append(self.memory[self.pointer])
            self.pointer = (self.pointer + 1) & 0xFF
            self.sent += 1
            # With POS the ACK bit is meant for the second byte.
            self.last_acked = bool(self.cr1(ACK)) or (self.first and bool(self.cr1(POS)))
            self.device_sends = self.last_acked
            self.first = False
            if self.cr1(STOP):
                self.stop()

    def status(self):
        flags = self.flags
        if self.received:
            flags |= RXNE
        if len(self.received) == 2:
            flags |= BTF
        if self.phase == "transmit":
            flags |= TXE | BTF
        return flags

    def read(self, offset):
        if offset == SR1:
            self.step()
            self.seen = self.status()
            return self.seen
        if offset == SR2:
            busy = self.phase != "idle"
            if self.seen & ADDR and self.flags & ADDR:
                self.flags &= ~ADDR
                self.phase = self.after_address
                self.device_sends = self.phase == "receive"
            return 3 if busy else 0
        if offset == DR:
            if not self.received:
                self.violations += 1
                return 0
            return self.received.pop(0)
        if offset == VIOLATIONS:
            return self.violations
        if offset == SENT:
            return self.sent
        return self.regs.get(offset, 0)

    def write(self, offset, value):
        if offset == SR1:
            self.flags &= value | ~AF
            return
        if offset == DR:
            self.write_data(value & 0xFF)
            return
        self.regs[offset] = value
        if offset != CR1:
            return
        if value & SWRST or not value & 1:
            self.idle()
        elif value & START:
            if self.phase == "receive" and self.last_acked:
                self.violations += 1
            self.idle()
            self.phase = "start"
            self.flags = SB
            self.regs[CR1] &= ~START
        elif value & STOP and not (self.phase == "receive" and self.device_sends
                                   and len(self.received) < 2):
            self.stop()

    def write_data(self, value):
        if self.phase == "start" and self.seen & SB:
            self.flags &= ~SB
            if value >> 1 != ADDRESS:
                self.flags |= AF
                self.phase = "refused"
                return
            self.flags |= ADDR
            self.phase = "address"
            self.after_address = "receive" if value & 1 else "transmit"
            self.first_write = True
            if value & 1:
                self.sent = 0
        elif self.phase == "transmit":
            if self.first_write:
                self.pointer = value
                self.first_write = False
            else:
                self.memory[self.pointer] = value
                self.pointer = (self.pointer + 1) & 0xFF
        else:
            self.violations += 1


if request.isInit:
    bus = Bus()
elif request.isRead:
    request.value = bus.read(request.offset)
else:
    bus.write(request.offset, request.value)
