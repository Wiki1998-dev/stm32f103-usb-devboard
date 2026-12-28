# Plain storage for registers whose behaviour does not matter to the firmware.
if request.isInit:
    regs = {}
elif request.isRead:
    request.value = regs.get(request.offset, 0)
else:
    regs[request.offset] = request.value
