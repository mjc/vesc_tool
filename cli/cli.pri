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
    cli/clibench.cpp \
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
    cli/clibench.h \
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

# Offline CLI benchmarks (from build dir: make bench / make bench-flame)
bench.target = bench
bench.commands = $$shell_quote($$OUT_PWD/$$TARGET) --bench
bench.depends = first
QMAKE_EXTRA_TARGETS += bench

bench_list.target = bench-list
bench_list.commands = $$shell_quote($$OUT_PWD/$$TARGET) --benchList
bench_list.depends = first
QMAKE_EXTRA_TARGETS += bench_list

bench_flame.target = bench-flame
bench_flame.commands = $$shell_quote($$OUT_PWD/$$TARGET) --benchFlame qml-compat-offscreen
bench_flame.depends = first
QMAKE_EXTRA_TARGETS += bench_flame

bench_heap.target = bench-heap
bench_heap.commands = $$shell_quote($$OUT_PWD/$$TARGET) --benchHeap build-pkg-from-desc
bench_heap.depends = first
QMAKE_EXTRA_TARGETS += bench_heap
