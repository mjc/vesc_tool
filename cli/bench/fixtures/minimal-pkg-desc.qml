import QtQuick 2.15

Item {
    property string pkgName: "bench-minimal"
    property string pkgLisp: "FIXTURE_DIR/print.lbm"
    property string pkgQml: "FIXTURE_DIR/minimal-ui.qml"
    property bool pkgQmlIsFullscreen: false
    property string pkgOutput: "BENCH_DIR/out-minimal.vescpkg"

    function isCompatible(rxp) {
        return rxp.hw === "VESC"
    }
}
