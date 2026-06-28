/*
    Offline CLI benchmarks for vesc_tool_cli (BUILD_CLI only).
*/

#include "clibench.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QtGlobal>
#include <QtMath>

#include <algorithm>

namespace {

struct CaseDef {
    QString name;
    QString tag;
    QStringList args;
};

static QString benchRoot()
{
    const QByteArray env = qgetenv("VESC_TOOL_BENCH_ROOT");
    if (!env.isEmpty()) {
        return QDir::cleanPath(QString::fromUtf8(env));
    }
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../../cli/bench");
}

static QString fixtureDir()
{
    return benchRoot() + "/fixtures";
}

static QString workDir()
{
    const QString dir = benchRoot() + "/.bench";
    QDir().mkpath(dir);
    return dir;
}

static QString mockArchive50()
{
    QStringList names;
    for (int i = 0;i < 50;i++) {
        names << QString("p%1").arg(i, 2, 10, QChar('0'));
    }
    names << "p25" << "1";
    return "mock:" + names.join(':');
}

static bool archiveAvailable()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + "/vesc_pkg_all.rcc";
    return QFile::exists(path);
}

static double runOnce(const QString &binary, const QStringList &args);

static bool prepareRuntimeFixtures(const QString &binary)
{
    const QString inPath = fixtureDir() + "/minimal-pkg-desc.qml";
    QFile in(inPath);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "missing fixture" << inPath;
        return false;
    }

    QString qml = QString::fromUtf8(in.readAll());
    in.close();
    qml.replace("FIXTURE_DIR", fixtureDir());
    qml.replace("BENCH_DIR", workDir());

    const QString outPath = workDir() + "/minimal-pkg-desc.qml";
    QFile out(outPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "could not write" << outPath;
        return false;
    }
    out.write(qml.toUtf8());
    out.close();

    const QString repoRoot = QDir::cleanPath(benchRoot() + "/../..");
    auto copyIfMissing = [](const QString &srcPath, const QString &dstPath) {
        if (QFile::exists(dstPath)) {
            return true;
        }
        if (!QFile::exists(srcPath)) {
            qWarning() << "missing fixture source" << srcPath;
            return false;
        }
        return QFile::copy(srcPath, dstPath);
    };

    copyIfMissing(repoRoot + "/res/bootloaders/generic.bin", fixtureDir() + "/generic.bin");
    copyIfMissing(repoRoot + "/res/config/6.06/info.xml", workDir() + "/info.xml");

    if (!QFile::exists(workDir() + "/out-minimal.vescpkg")) {
        if (runOnce(binary, {"--buildPkgFromDesc", outPath}) < 0) {
            qWarning() << "could not seed out-minimal.vescpkg for repack bench";
        }
    }

    return true;
}

static QVector<CaseDef> allCases()
{
    const QString fix = fixtureDir();
    const QString wrk = workDir();

    return {
        {"startup-version", {}, {"--version"}},
        {"startup-about", {}, {"--about"}},
        {"find-package-mock", {}, {"--testFindPackageByName", "mock:foo:bar:foo:1"}},
        {"find-package-mock-50", {}, {"--testFindPackageByName", mockArchive50()}},
        {"qml-compat-offscreen", {}, {"--testFindPackageByName", "compat:VESC:1"}},
        {"qml-compat-miss", {}, {"--testFindPackageByName", "compat:OTHER:0"}},
        {"pack-lisp", {}, {"--packLisp", fix + "/print.lbm:" + wrk + "/packed.lbm"}},
        {"pack-lisp-reduce", {}, {"--packLisp", fix + "/print.lbm:" + wrk + "/packed-reduce.lbm", "--reduceLisp"}},
        {"pack-firmware", {}, {"--packFirmware", fix + "/generic.bin:" + wrk + "/packed-fw.bin"}},
        {"xml-conf-to-code", {}, {"--xmlConfToCode", wrk + "/info.xml"}},
        {"build-pkg-from-desc", {}, {"--buildPkgFromDesc", wrk + "/minimal-pkg-desc.qml",
                                     "--testPkgDesc", "vesc:VESC:"}},
        {"build-pkg-from-desc-reduce", {}, {"--buildPkgFromDesc", wrk + "/minimal-pkg-desc.qml",
                                            "--reduceLisp", "--testPkgDesc", "vesc:VESC:"}},
        {"build-pkg-repack", {}, {"--buildPkg", wrk + "/out-minimal.vescpkg:" + fix + "/print.lbm:"
                                  + fix + "/minimal-ui.qml:0"}},
        {"package-archive-lookup", {"archive"}, {"--testFindPackageByName", "refloat:1"}},
        {"download-package-archive", {"network"}, {"--downloadPackageArchive"}},
    };
}

static QVector<CaseDef> selectedCases(const CliBench::Options &opt)
{
    QVector<CaseDef> out;
    const auto cases = allCases();

    for (const auto &c : cases) {
        if (!opt.cases.isEmpty() && !opt.cases.contains(c.name)) {
            continue;
        }
        if (c.tag == "archive") {
            if (!opt.withArchive) {
                continue;
            }
            if (!archiveAvailable()) {
                qWarning() << "skip" << c.name << "(no package archive; run --downloadPackageArchive first)";
                continue;
            }
        }
        if (c.tag == "network") {
            qWarning() << "skip" << c.name << "(network; not included in offline bench)";
            continue;
        }
        out.append(c);
    }

    return out;
}

struct Stats {
    int n = 0;
    double meanMs = 0;
    double stddevMs = 0;
    double minMs = 0;
    double maxMs = 0;
    double medianMs = 0;
    double p95Ms = 0;
};

static double percentile(const QVector<double> &sorted, double p)
{
    if (sorted.isEmpty()) {
        return 0;
    }
    const int idx = qBound(0, int(qRound((sorted.size() - 1) * p)), sorted.size() - 1);
    return sorted.at(idx);
}

static Stats computeStats(QVector<double> samples)
{
    Stats s;
    s.n = samples.size();
    if (samples.isEmpty()) {
        return s;
    }

    std::sort(samples.begin(), samples.end());
    s.minMs = samples.first();
    s.maxMs = samples.last();
    s.medianMs = percentile(samples, 0.50);
    s.p95Ms = percentile(samples, 0.95);

    double sum = 0;
    for (double v : samples) {
        sum += v;
    }
    s.meanMs = sum / samples.size();

    if (samples.size() > 1) {
        double var = 0;
        for (double v : samples) {
            const double d = v - s.meanMs;
            var += d * d;
        }
        var /= (samples.size() - 1);
        s.stddevMs = qSqrt(var);
    }

    return s;
}

static double runOnce(const QString &binary, const QStringList &args)
{
    QProcess proc;
    proc.setProgram(binary);
    proc.setArguments(args);
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());

    QElapsedTimer timer;
    timer.start();
    proc.start();
    if (!proc.waitForStarted()) {
        qCritical() << "failed to start" << binary << args;
        return -1;
    }
    if (!proc.waitForFinished(120000)) {
        proc.kill();
        qCritical() << "timeout:" << binary << args;
        return -1;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        qCritical() << "command failed (exit" << proc.exitCode() << "):" << binary << args;
        return -1;
    }

    return timer.elapsed();
}

static Stats benchCase(const QString &binary, const CaseDef &c, int warmup, int samples)
{
    for (int i = 0;i < warmup;i++) {
        if (runOnce(binary, c.args) < 0) {
            return {};
        }
    }

    QVector<double> times;
    times.reserve(samples);
    for (int i = 0;i < samples;i++) {
        const double ms = runOnce(binary, c.args);
        if (ms < 0) {
            return {};
        }
        times.append(ms);
    }

    return computeStats(times);
}

static void printStatsText(const CaseDef &c, const Stats &s)
{
    qInfo().noquote() << QString("%1: median %2 ms | mean %3 ± %4 ms | p95 %5 ms | min %6 | max %7 (n=%8)")
                             .arg(c.name)
                             .arg(s.medianMs, 0, 'f', 2)
                             .arg(s.meanMs, 0, 'f', 2)
                             .arg(s.stddevMs, 0, 'f', 2)
                             .arg(s.p95Ms, 0, 'f', 2)
                             .arg(s.minMs, 0, 'f', 2)
                             .arg(s.maxMs, 0, 'f', 2)
                             .arg(s.n);
}

static QJsonObject statsJson(const CaseDef &c, const Stats &s)
{
    QJsonObject obj;
    obj.insert("case", c.name);
    obj.insert("samples", s.n);
    obj.insert("mean_ms", s.meanMs);
    obj.insert("stddev_ms", s.stddevMs);
    obj.insert("min_ms", s.minMs);
    obj.insert("max_ms", s.maxMs);
    obj.insert("median_ms", s.medianMs);
    obj.insert("p95_ms", s.p95Ms);
    return obj;
}

static QString findExecutable(const QStringList &candidates)
{
    for (const QString &name : candidates) {
        QProcess which;
        which.start("sh", {"-c", QString("command -v %1").arg(name)});
        if (!which.waitForFinished(5000) || which.exitCode() != 0) {
            continue;
        }
        const QString path = QString::fromUtf8(which.readAllStandardOutput()).trimmed();
        if (!path.isEmpty()) {
            return path;
        }
    }
    return {};
}

static bool caseNeedsPrepare(const QString &name)
{
    return name.startsWith("build-") || name.startsWith("pack-") || name == "xml-conf-to-code";
}

static int runFlamegraph(const CliBench::Options &opt, const CaseDef &c, const QString &binary)
{
    const QString perf = findExecutable({"perf", "/run/current-system/sw/bin/perf"});
    const QString collapse = findExecutable({"inferno-collapse-perf"});
    const QString flamegraph = findExecutable({"inferno-flamegraph"});

    if (perf.isEmpty() || collapse.isEmpty() || flamegraph.isEmpty()) {
        qCritical() << "need perf, inferno-collapse-perf, and inferno-flamegraph in PATH";
        qCritical() << "NixOS: nix shell nixpkgs#linuxPackages.perf nixpkgs#inferno";
        qCritical() << "may also need: sudo sysctl kernel.perf_event_paranoid=1";
        return 1;
    }

    QDir().mkpath(opt.flameOutDir);
    const QString dataPath = workDir() + "/" + c.name + ".perf.data";
    const QString svgPath = QDir(opt.flameOutDir).filePath(c.name + ".svg");

    {
        QStringList perfArgs = {
            "record", "-g", "-F", QString::number(opt.flameFreq),
            "--call-graph", "dwarf", "-o", dataPath, "--", binary
        };
        perfArgs.append(c.args);

        QProcess record;
        record.setProgram(perf);
        record.setArguments(perfArgs);
        record.setStandardOutputFile(QProcess::nullDevice());
        qInfo() << "perf record" << c.name;
        record.start();
        if (!record.waitForFinished(120000) || record.exitCode() != 0) {
            qCritical() << "perf record failed for" << c.name;
            return 1;
        }
    }

    const QString pipeline = QString("%1 script -i %2 | %3 | %4 > %5")
                                 .arg(perf, dataPath, collapse, flamegraph, svgPath);

    QProcess pipe;
    pipe.start("sh", {"-c", pipeline});
    if (!pipe.waitForFinished(120000) || pipe.exitCode() != 0) {
        qCritical() << "flamegraph pipeline failed for" << c.name;
        return 1;
    }

    qInfo() << "wrote" << svgPath;
    return 0;
}

static int runHeaptrack(const CliBench::Options &opt, const CaseDef &c, const QString &binary)
{
    const QString heaptrack = findExecutable({"heaptrack"});
    const QString heaptrackPrint = findExecutable({"heaptrack_print"});

    if (heaptrack.isEmpty() || heaptrackPrint.isEmpty()) {
        qCritical() << "need heaptrack and heaptrack_print in PATH";
        qCritical() << "NixOS: nix shell nixpkgs#heaptrack";
        return 1;
    }

    QDir().mkpath(opt.heapOutDir);
    const QString dataBase = QDir(opt.heapOutDir).filePath(c.name);
    const QString dataPath = dataBase + ".zst";
    const QString reportPath = QDir(opt.heapOutDir).filePath(c.name + ".txt");

    {
        QStringList heapArgs = {"--record-only", "-o", dataBase, binary};
        heapArgs.append(c.args);

        QProcess record;
        record.setProgram(heaptrack);
        record.setArguments(heapArgs);
        record.setStandardOutputFile(QProcess::nullDevice());
        qInfo() << "heaptrack" << c.name;
        record.start();
        if (!record.waitForFinished(120000) || record.exitCode() != 0) {
            qCritical() << "heaptrack failed for" << c.name;
            return 1;
        }
    }

    if (!QFile::exists(dataPath)) {
        qCritical() << "heaptrack data missing:" << dataPath;
        return 1;
    }

    QProcess print;
    print.setProgram(heaptrackPrint);
    print.setArguments({"-f", dataPath});
    print.setStandardOutputFile(reportPath);
    print.setStandardErrorFile(QProcess::nullDevice());
    qInfo() << "heaptrack_print" << c.name;
    print.start();
    if (!print.waitForFinished(120000) || print.exitCode() != 0) {
        qCritical() << "heaptrack_print failed for" << c.name;
        return 1;
    }

    qInfo() << "wrote" << dataPath << "and" << reportPath;
    return 0;
}

} // namespace

int CliBench::run(const Options &opt)
{
    const QString binary = QCoreApplication::applicationFilePath();
    const auto cases = selectedCases(opt);
    if (cases.isEmpty()) {
        qCritical() << "no benchmark cases selected";
        return 1;
    }

    if (opt.listOnly) {
        for (const auto &c : cases) {
            qInfo().noquote() << c.name << c.args;
        }
        return 0;
    }

    if (!opt.flameCase.isEmpty() || !opt.heapCase.isEmpty()) {
        const QString profileName = !opt.flameCase.isEmpty() ? opt.flameCase : opt.heapCase;
        for (const auto &c : cases) {
            if (c.name != profileName) {
                continue;
            }
            if (caseNeedsPrepare(c.name) && !prepareRuntimeFixtures(binary)) {
                return 1;
            }
            if (!opt.flameCase.isEmpty()) {
                return runFlamegraph(opt, c, binary);
            }
            return runHeaptrack(opt, c, binary);
        }
        qCritical() << "unknown bench case for profiling:" << profileName;
        return 1;
    }

    if (!prepareRuntimeFixtures(binary)) {
        return 1;
    }

    QJsonArray jsonRows;
    int failed = 0;

    qInfo() << "bench binary:" << binary;
    qInfo() << "warmup:" << opt.warmup << "samples:" << opt.samples;

    for (const auto &c : cases) {
        const Stats stats = benchCase(binary, c, opt.warmup, opt.samples);
        if (stats.n <= 0) {
            failed++;
            continue;
        }

        if (opt.json) {
            jsonRows.append(statsJson(c, stats));
        } else {
            printStatsText(c, stats);
        }
    }

    if (opt.json) {
        const QJsonDocument doc(jsonRows);
        fprintf(stdout, "%s\n", doc.toJson(QJsonDocument::Indented).constData());
    }

    return failed > 0 ? 1 : 0;
}
