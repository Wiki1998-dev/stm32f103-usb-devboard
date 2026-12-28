*** Settings ***
Suite Setup       Setup
Suite Teardown    Teardown
Test Setup        Start Board
Test Teardown     Test Teardown
Resource          ${RENODEKEYWORDS}

*** Keywords ***
Start Board
    [Arguments]    ${before_start}=version
    Execute Command          include @${CURDIR}/devboard.resc
    Execute Command          ${before_start}
    Create Terminal Tester   sysbus.usart1    timeout=8
    Wait For Prompt After Banner

Wait For Prompt After Banner
    Start Emulation
    Wait For Line On Uart    stm32f103-usb-devboard rev 0.3, firmware 1.0.0
    Wait For Prompt On Uart  ${SPACE}

Run
    [Arguments]    ${command}
    Write Line To Uart       ${command}

I2C Protocol Was Respected
    ${violations}=           Execute Command    sysbus ReadDoubleWord 0x40005BF0
    Should Be Equal As Integers    ${violations}    0

*** Test Cases ***
Starts And Reports Its State
    Run                      info
    Wait For Line On Uart    serial${SPACE*3}31FF67065250383449231643
    Wait For Line On Uart    clock${SPACE*4}72 MHz, crystal
    Wait For Line On Uart    supply${SPACE*3}3300 mV
    Wait For Line On Uart    reset${SPACE*4}power on
    Wait For Line On Uart    overrun 0, framing 0, dropped 0
    Wait For Line On Uart    fault${SPACE*4}none

Self Test Passes On A Good Board
    Run                      selftest
    Wait For Line On Uart    TEST flash PASS checksum correct
    Wait For Line On Uart    TEST ram PASS
    Wait For Line On Uart    TEST i2c_pullups PASS
    Wait For Line On Uart    TEST bridges PASS
    Wait For Line On Uart    RESULT PASS 0/11
    Run                      selftest
    Wait For Line On Uart    RESULT PASS 0/11

Self Test Finds Missing Resistors
    Execute Command          sysbus WriteDoubleWord 0x40010BF0 0
    Execute Command          sysbus WriteDoubleWord 0x40010FF0 0x0400
    Execute Command          sysbus WriteDoubleWord 0x40010FF4 0
    Run                      selftest
    Wait For Line On Uart    TEST boot1 FAIL R6 missing or open
    Wait For Line On Uart    TEST i2c_pullups FAIL SDA low, check R5
    Wait For Line On Uart    TEST usb FAIL D+ low, check R3
    Wait For Line On Uart    RESULT FAIL 3/11

Self Test Finds A Solder Bridge
    Execute Command          sysbus WriteDoubleWord 0x40010FF8 0x0060
    Run                      selftest
    Wait For Line On Uart    TEST bridges FAIL first at PB5
    Wait For Line On Uart    RESULT FAIL 1/11

Self Test Finds A Pin Shorted To Ground
    Execute Command          sysbus WriteDoubleWord 0x40010BF4 0x0008
    Run                      selftest
    Wait For Line On Uart    TEST bridges FAIL
    Wait For Line On Uart    RESULT FAIL 1/11

Self Test Finds Damaged Program Memory
    Execute Command          sysbus WriteByte 0x08003000 0x55
    Run                      selftest
    Wait For Line On Uart    TEST flash FAIL checksum wrong

Runs Without The Crystal
    [Setup]                  Start Board    sysbus WriteDoubleWord 0x400213F0 1
    Run                      info
    Wait For Line On Uart    clock${SPACE*4}64 MHz, internal RC (crystal failed)
    Run                      selftest
    Wait For Line On Uart    TEST crystal FAIL 64 MHz

Finds And Writes An I2C Device
    Run                      scan
    Wait For Line On Uart    0x50
    Wait For Line On Uart    1 found
    Run                      write 0x50 0x10 0xaa 0xbb 0xcc
    Wait For Line On Uart    ok
    Run                      read 0x50 0x0f 5
    Wait For Line On Uart    6c aa bb cc 88
    Run                      read 0x51 0
    Wait For Line On Uart    error: no answer
    I2C Protocol Was Respected

Ends I2C Reads Of Every Length Correctly
    FOR    ${length}    IN RANGE    1    33
        Run                      read 0x50 0x20 ${length}
        ${last}=                 Evaluate    "%02x" % (((0x20 + ${length} - 1) * 7 + 3) & 255)
        Wait For Line On Uart    ${last}$    treatAsRegex=true
        ${sent}=                 Execute Command    sysbus ReadDoubleWord 0x40005BF4
        Should Be Equal As Integers    ${sent}    ${length}
    END
    I2C Protocol Was Respected

Reports A Crash After The Restart
    Run                      crash fault
    Wait For Line On Uart    last crash: cpu fault
    Wait For Prompt On Uart  ${SPACE}
    Run                      fault
    Wait For Line On Uart    pc${SPACE*7}0800[0-9a-f]{4}    treatAsRegex=true
    Wait For Line On Uart    cfsr${SPACE*5}00010000
    # The record is shown only once
    Run                      reset
    Wait For Prompt After Banner
    Run                      fault
    Wait For Line On Uart    none

Watchdog Ends A Hang
    Run                      crash hang
    Wait For Line On Uart    stm32f103-usb-devboard rev 0.3    timeout=3

Stays Up When Idle
    Execute Command          pause
    Execute Command          emulation RunFor "30"
    Start Emulation
    Run                      info
    Wait For Line On Uart    uptime${SPACE*3}3[0-9] s    treatAsRegex=true

Rejects Wrong Input
    Run                      nonsense
    Wait For Line On Uart    error: unknown command 'nonsense'
    Run                      read 0x80 0
    Wait For Line On Uart    error: bad number
    Run                      read 0x50
    Wait For Line On Uart    usage: read <addr> <reg> [count]

Restarts On Command
    Run                      reset
    Wait For Line On Uart    restarting
    Wait For Prompt After Banner
