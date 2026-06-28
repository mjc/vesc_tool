# Headless CLI for MCP — no Widgets; Qt Quick (offscreen) for package QML compat checks.

DEFINES += BUILD_CLI

# Drop GUI-only features from the shared defines in vesc_tool.pro
DEFINES -= HAS_POS
DEFINES -= HAS_GAMEPAD

TARGET = vesc_tool_cli

# Core + QML/Quick (offscreen) for isCompatible(); no widgets/quickcontrols/svg.
QT = core network qml quick gui
contains(DEFINES, HAS_SERIALPORT) {
    QT += serialport
}
contains(DEFINES, HAS_BLUETOOTH) {
    QT += bluetooth
}

CONFIG += console
CONFIG -= app_bundle

SOURCES += \
    cli/climain.cpp \
    bleuartdummy.cpp \
    codeloader.cpp \
    packet.cpp \
    tcphub.cpp \
    udpserversimple.cpp \
    vbytearray.cpp \
    commands.cpp \
    configparams.cpp \
    configparam.cpp \
    vescinterface.cpp \
    utility.cpp \
    tcpserversimple.cpp \
    hexfile.cpp

HEADERS += \
    bleuartdummy.h \
    codeloader.h \
    packet.h \
    tcphub.h \
    udpserversimple.h \
    vbytearray.h \
    commands.h \
    datatypes.h \
    configparams.h \
    configparam.h \
    vescinterface.h \
    utility.h \
    tcpserversimple.h \
    hexfile.h

contains(DEFINES, HAS_BLUETOOTH) {
    SOURCES += bleuart.cpp
    HEADERS += bleuart.h
}

include($$PWD/../lzokay/lzokay.pri)
include($$PWD/../heatshrink/heatshrink.pri)
include($$PWD/../maddy/maddy.pri)

RESOURCES += res/config/res_config.qrc

build_original {
    DEFINES += VER_ORIGINAL
} else:build_platinum {
    DEFINES += VER_PLATINUM
} else:build_gold {
    DEFINES += VER_GOLD
} else:build_silver {
    DEFINES += VER_SILVER
} else:build_bronze {
    DEFINES += VER_BRONZE
} else:build_free {
    DEFINES += VER_FREE
} else {
    DEFINES += VER_NEUTRAL
}
