// FeatureGate decides when the DLSS UI shows a compatibility warning. Its
// stated policy is leniency — an unknown driver, Proton version or fork must
// never warn — because a false warning on a working setup is worse than a
// missing one. That policy is a handful of `if`s spread across one function,
// and it is exactly the kind of thing a well-meaning refactor tightens.

#include <QTest>

#include "core/FeatureGate.h"

using namespace FeatureGate;

class TstFeatureGate : public QObject
{
    Q_OBJECT

private slots:
    void everyFeatureHasARequirement();
    void unknownDriverNeverWarns();
    void unknownProtonNeverWarns();
    void unknownForkNeverWarns();
    void driverBelowMinimum();
    void driverAtMinimumIsFine();
    void protonComparesByMajorOnly();
    void removedBeyondMaxProton();
    void forkRulesUseFullPrecision();
    void wrongForkWhenNoRuleForIt();
    void noRequirementsAlwaysSupported();
    void valveIsItsOwnFork();
    void forkMinZeroMeansAnyVersion();
    void wrongForkWithoutKnownVersion();
    void unknownGpuNeverWarns();
    void gpuBelowMinimum();
    void perGpuDriverOverride();
    void unknownVendorsNeverWarn();
    void wrongGpuVendor();
    void unneededFromDriver();
    void unneededFromFork();
    void generationFromArchitecture_data();
    void generationFromArchitecture();
    void realFeatures_data();
    void realFeatures();
};

void TstFeatureGate::everyFeatureHasARequirement()
{
    // requirementFor() ends in a fallthrough returning an empty Requirement.
    // A new enumerator that forgets its table entry would land there silently,
    // gating nothing — so assert every one of them carries something.
    const QList<Feature> all = {
        Feature::SmoothMotion, Feature::MultiFrameGen, Feature::RayReconstruction,
        Feature::DlssgMode, Feature::DynamicFrameGen, Feature::D3D12ShaderExtensions, Feature::FgPreset, Feature::Reflex,
        Feature::Vkd3dLowLatency, Feature::D7vk, Feature::DisableAutoHdr,
        Feature::Vkd3dDescriptorHeap, Feature::FrameGen, Feature::NtsyncOptIn,
        Feature::NtsyncDisable, Feature::DlssUpgrade, Feature::DlssUpgradeVersion,
        Feature::NoSteamInput, Feature::PreferSdl, Feature::DlssOverrides,
        Feature::SuperResolution, Feature::DlssIndicator, Feature::NgxUpdater,
        Feature::ProtonWayland, Feature::ProtonHdr, Feature::HdrWsiLayer,
        Feature::DlssScalingRatio, Feature::ForceHdr, Feature::StreamlineUpgrade,
        Feature::Vkd3dNoDescriptorHeap,
    };
    for (Feature f : all) {
        const Requirement& req = requirementFor(f);
        const bool hasSomething = !req.minDriver.isNull() || !req.minProton.isNull()
                                  || !req.maxProton.isNull() || !req.minCachyOS.isNull()
                                  || !req.minGE.isNull() || !req.minValve.isNull()
                                  || req.minGpu != GpuGeneration::Unknown
                                  || req.vendor.has_value()
                                  || !req.unneededFromDriver.isNull();
        QVERIFY2(hasSomething, "a Feature has no requirement — missing table entry?");
        QVERIFY2(!req.note.isEmpty(), "a Feature has no explanatory note");
    }
}

void TstFeatureGate::unknownDriverNeverWarns()
{
    Requirement req;
    req.minDriver = QVersionNumber(999, 0);
    req.note = "needs a driver from the future";

    Context ctx;                  // driver is null == unknown
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
    QVERIFY(evaluate(req, ctx).message.isEmpty());
}

void TstFeatureGate::unknownProtonNeverWarns()
{
    Requirement req;
    req.minProton = QVersionNumber(99);
    req.note = "needs Proton 99";

    Context ctx;
    ctx.proton = QVersionNumber(9);
    ctx.protonKnown = false;      // e.g. "steam-proton" or an absolute path
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    // A known flag with a null version is equally unusable.
    Context nullVersion;
    nullVersion.protonKnown = true;
    QCOMPARE(evaluate(req, nullVersion).status, Status::Supported);
}

void TstFeatureGate::unknownForkNeverWarns()
{
    Requirement req;
    req.minCachyOS = QVersionNumber(11, 0, 20260703);
    req.forkNote = "CachyOS only";

    Context ctx;
    ctx.proton = QVersionNumber(9, 0);
    ctx.protonKnown = true;
    ctx.fork = Fork::Unknown;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::driverBelowMinimum()
{
    Requirement req;
    req.minDriver = QVersionNumber(575, 51, 2);
    req.note = "NVIDIA driver >= 575.51";

    Context ctx;
    ctx.driver = QVersionNumber(550, 40);

    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::BelowMinDriver);
    QVERIFY2(r.message.contains("550.40"), qPrintable(r.message));
    QVERIFY2(r.message.contains(req.note), qPrintable(r.message));
}

void TstFeatureGate::driverAtMinimumIsFine()
{
    Requirement req;
    req.minDriver = QVersionNumber(575, 51, 2);

    Context ctx;
    ctx.driver = QVersionNumber(575, 51, 2);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.driver = QVersionNumber(580);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::protonComparesByMajorOnly()
{
    Requirement req;
    req.minProton = QVersionNumber(10);
    req.note = "Proton >= 10";

    Context ctx;
    ctx.protonKnown = true;

    ctx.proton = QVersionNumber(9, 99, 99999999);
    QCOMPARE(evaluate(req, ctx).status, Status::BelowMinProton);

    // 10.0 with a lower minor still passes: only the major segment counts.
    ctx.proton = QVersionNumber(10, 0, 0);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::removedBeyondMaxProton()
{
    Requirement req;
    req.maxProton = QVersionNumber(9);

    Context ctx;
    ctx.protonKnown = true;

    ctx.proton = QVersionNumber(9, 5);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.proton = QVersionNumber(10, 0);
    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::Removed);
    QVERIFY2(r.message.contains("9"), qPrintable(r.message));
}

void TstFeatureGate::forkRulesUseFullPrecision()
{
    // Proton-CachyOS encodes its build date in the patch segment, so unlike the
    // coarse minProton check this comparison has to look past the major.
    Requirement req;
    req.minCachyOS = QVersionNumber(11, 0, 20260703);
    req.note = "Proton-CachyOS >= 11.0-20260703";

    Context ctx;
    ctx.protonKnown = true;
    ctx.fork = Fork::CachyOS;

    ctx.proton = QVersionNumber(11, 0, 20260702);   // one day too old
    QCOMPARE(evaluate(req, ctx).status, Status::BelowMinProton);

    ctx.proton = QVersionNumber(11, 0, 20260703);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.proton = QVersionNumber(11, 0, 20260901);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::wrongForkWhenNoRuleForIt()
{
    Requirement req;
    req.minCachyOS = QVersionNumber(11, 0, 20260703);
    req.note = "generic note";
    req.forkNote = "only available in Proton-CachyOS";

    Context ctx;
    ctx.protonKnown = true;
    ctx.proton = QVersionNumber(11, 0);
    ctx.fork = Fork::GE;            // no minGE rule -> not available here

    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::WrongFork);
    QCOMPARE(r.message, req.forkNote);

    // forkNote is optional; note is the fallback.
    req.forkNote.clear();
    QCOMPARE(evaluate(req, ctx).message, req.note);
}

void TstFeatureGate::noRequirementsAlwaysSupported()
{
    const Requirement req;
    Context ctx;
    ctx.driver = QVersionNumber(1, 0);
    ctx.proton = QVersionNumber(1, 0);
    ctx.protonKnown = true;
    ctx.fork = Fork::GE;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::valveIsItsOwnFork()
{
    // Before Fork::Valve existed, every non-CachyOS fork read minGE. A Valve
    // build must not borrow GE's rule: d7vk is GE/CachyOS-only.
    Requirement req;
    req.minGE = QVersionNumber(11, 1);
    req.forkNote = "GE only";

    Context ctx;
    ctx.protonKnown = true;
    ctx.proton = QVersionNumber(11, 0, 2);
    ctx.fork = Fork::Valve;
    QCOMPARE(evaluate(req, ctx).status, Status::WrongFork);

    req.minValve = QVersionNumber(11, 0, 3);
    QCOMPARE(evaluate(req, ctx).status, Status::BelowMinProton);
    req.minValve = QVersionNumber(11, 0, 2);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::forkMinZeroMeansAnyVersion()
{
    // Adding a Valve rule must not turn the forks into WrongFork, so they
    // carry QVersionNumber(0): "any version of this fork".
    Requirement req;
    req.minValve = QVersionNumber(11, 0, 2);
    req.minGE = QVersionNumber(0);

    Context ctx;
    ctx.protonKnown = true;
    ctx.fork = Fork::GE;
    ctx.proton = QVersionNumber(9, 20);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.fork = Fork::CachyOS;        // no rule at all for CachyOS
    QCOMPARE(evaluate(req, ctx).status, Status::WrongFork);
}

void TstFeatureGate::wrongForkWithoutKnownVersion()
{
    // A Valve directory whose version file is missing still is Valve, and
    // still has no CachyOS-only feature.
    Requirement req;
    req.minCachyOS = QVersionNumber(11, 0, 20260601);
    req.forkNote = "CachyOS only";

    Context ctx;
    ctx.fork = Fork::Valve;
    ctx.protonKnown = false;
    QCOMPARE(evaluate(req, ctx).status, Status::WrongFork);

    // ...but an unknown version on the right fork stays silent.
    ctx.fork = Fork::CachyOS;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::unknownGpuNeverWarns()
{
    Requirement req;
    req.minGpu = GpuGeneration::Blackwell;
    req.note = "RTX 50 only";

    Context ctx;                     // gpu Unknown
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::gpuBelowMinimum()
{
    Requirement req;
    req.minGpu = GpuGeneration::Ada;
    req.note = "generic";
    req.gpuNote = "needs RTX 40 or newer";

    Context ctx;
    ctx.gpu = GpuGeneration::Ampere;
    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::UnsupportedGpu);
    QCOMPARE(r.message, req.gpuNote);

    ctx.gpu = GpuGeneration::Ada;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
    ctx.gpu = GpuGeneration::Blackwell;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::perGpuDriverOverride()
{
    // Smooth Motion: RTX 50 from 575.51.02, RTX 40 only from 580.82.07.
    const Requirement& req = requirementFor(Feature::SmoothMotion);

    Context ctx;
    ctx.driver = QVersionNumber(576, 0);
    ctx.gpu = GpuGeneration::Ada;
    QCOMPARE(evaluate(req, ctx).status, Status::BelowMinDriver);

    ctx.driver = QVersionNumber(580, 82, 7);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.driver = QVersionNumber(575, 51, 2);
    ctx.gpu = GpuGeneration::Blackwell;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    // Unknown GPU: held to the lowest minimum, never the stricter one.
    ctx.gpu = GpuGeneration::Unknown;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);
}

void TstFeatureGate::unknownVendorsNeverWarn()
{
    // An empty vendor list is "detection has not run or found nothing it
    // knows", never "no NVIDIA here".
    Context ctx;
    QCOMPARE(evaluate(requirementFor(Feature::SuperResolution), ctx).status, Status::Supported);
}

void TstFeatureGate::wrongGpuVendor()
{
    const Requirement& req = requirementFor(Feature::FrameGen);

    Context ctx;
    ctx.vendors = {GpuVendor::AMD};
    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::WrongGpuVendor);
    QCOMPARE(r.message, QStringLiteral("needs an NVIDIA GPU"));

    // A hybrid laptop has both, and the NVIDIA one is what counts.
    ctx.vendors = {GpuVendor::AMD, GpuVendor::NVIDIA};
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    // Vendor-neutral options do not care.
    ctx.vendors = {GpuVendor::Intel};
    QCOMPARE(evaluate(requirementFor(Feature::PreferSdl), ctx).status, Status::Supported);
}

void TstFeatureGate::unneededFromDriver()
{
    const Requirement& req = requirementFor(Feature::HdrWsiLayer);

    Context ctx;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);   // driver unknown

    ctx.driver = QVersionNumber(590, 48, 1);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.driver = QVersionNumber(595);
    QCOMPARE(evaluate(req, ctx).status, Status::Unneeded);

    ctx.driver = QVersionNumber(615, 71, 9);
    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::Unneeded);
    QVERIFY(r.message.endsWith(QStringLiteral("(detected 615.71.9)")));
}

void TstFeatureGate::unneededFromFork()
{
    Requirement req;
    req.minGE = QVersionNumber(10, 1);
    req.minCachyOS = QVersionNumber(0);
    req.unneededFromFork[Fork::GE] = QVersionNumber(11, 9);
    req.note = QStringLiteral("needs GE-Proton 10-1");
    req.unneededNote = QStringLiteral("GE does it itself");

    Context ctx;
    ctx.fork = Fork::GE;
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);   // version unknown

    ctx.protonKnown = true;
    ctx.proton = QVersionNumber(11, 8);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    ctx.proton = QVersionNumber(11, 9);
    const Result r = evaluate(req, ctx);
    QCOMPARE(r.status, Status::Unneeded);
    QCOMPARE(r.message, QStringLiteral("GE does it itself"));

    // Too old comes first: the version check outranks "unneeded".
    req.unneededFromFork[Fork::GE] = QVersionNumber(9);
    ctx.proton = QVersionNumber(9, 27);
    QCOMPARE(evaluate(req, ctx).status, Status::BelowMinProton);

    // Another fork has no entry and is unaffected.
    ctx.fork = Fork::CachyOS;
    ctx.proton = QVersionNumber(11, 0, 20261015);
    QCOMPARE(evaluate(req, ctx).status, Status::Supported);

    // Driver and fork together: both have to hold, and unknown holds neither.
    Requirement both;
    both.unneededFromDriver = QVersionNumber(615);
    both.unneededFromFork[Fork::GE] = QVersionNumber(11, 12);
    both.unneededNote = QStringLiteral("not needed");
    Context c;
    c.fork = Fork::GE;
    c.protonKnown = true;
    c.proton = QVersionNumber(11, 12);
    QCOMPARE(evaluate(both, c).status, Status::Supported);   // driver unknown
    c.driver = QVersionNumber(610, 57, 4);
    QCOMPARE(evaluate(both, c).status, Status::Supported);
    c.driver = QVersionNumber(620, 70, 6);
    const Result met = evaluate(both, c);
    QCOMPARE(met.status, Status::Unneeded);
    QCOMPARE(met.message, QStringLiteral("not needed (detected 620.70.6)"));
    c.proton = QVersionNumber(11, 11);
    QCOMPARE(evaluate(both, c).status, Status::Supported);
    c.proton = {};
    c.protonKnown = false;
    QCOMPARE(evaluate(both, c).status, Status::Supported);
}

void TstFeatureGate::generationFromArchitecture_data()
{
    QTest::addColumn<QString>("architecture");
    QTest::addColumn<int>("expected");

    QTest::newRow("blackwell") << "Blackwell" << int(GpuGeneration::Blackwell);
    QTest::newRow("ada")       << "Ada Lovelace" << int(GpuGeneration::Ada);
    QTest::newRow("ampere")    << "Ampere" << int(GpuGeneration::Ampere);
    QTest::newRow("turing")    << "Turing" << int(GpuGeneration::Turing);
    QTest::newRow("pascal")    << "Pascal" << int(GpuGeneration::PreTuring);
    QTest::newRow("hopper")    << "Hopper" << int(GpuGeneration::Unknown);
    QTest::newRow("empty")     << "" << int(GpuGeneration::Unknown);
}

void TstFeatureGate::generationFromArchitecture()
{
    QFETCH(QString, architecture);
    QFETCH(int, expected);
    QCOMPARE(int(FeatureGate::generationFromArchitecture(architecture)), expected);
}

void TstFeatureGate::realFeatures_data()
{
    QTest::addColumn<int>("feature");
    QTest::addColumn<QVersionNumber>("driver");
    QTest::addColumn<QVersionNumber>("proton");
    QTest::addColumn<int>("fork");
    QTest::addColumn<int>("gpu");
    QTest::addColumn<int>("expected");

    const auto rowGpu = [](const char* name, Feature f, QVersionNumber driver,
                           QVersionNumber proton, Fork fork, GpuGeneration gpu,
                           Status expected) {
        QTest::newRow(name) << int(f) << driver << proton << int(fork) << int(gpu)
                            << int(expected);
    };
    const auto row = [&](const char* name, Feature f, QVersionNumber driver,
                         QVersionNumber proton, Fork fork, Status expected) {
        rowGpu(name, f, driver, proton, fork, GpuGeneration::Unknown, expected);
    };

    row("smooth motion on an old driver", Feature::SmoothMotion,
        QVersionNumber(550), {}, Fork::Unknown, Status::BelowMinDriver);
    row("smooth motion on a current driver", Feature::SmoothMotion,
        QVersionNumber(580, 10), {}, Fork::Unknown, Status::Supported);

    row("multi frame gen needs driver 570", Feature::MultiFrameGen,
        QVersionNumber(560), QVersionNumber(10), Fork::CachyOS, Status::BelowMinDriver);
    row("multi frame gen needs proton 10", Feature::MultiFrameGen,
        QVersionNumber(575), QVersionNumber(9), Fork::CachyOS, Status::BelowMinProton);

    row("vkd3d low latency on GE is the wrong fork", Feature::Vkd3dLowLatency,
        QVersionNumber(580), QVersionNumber(11, 0, 20260901), Fork::GE, Status::WrongFork);
    row("vkd3d low latency on new CachyOS", Feature::Vkd3dLowLatency,
        QVersionNumber(580), QVersionNumber(11, 0, 20260703), Fork::CachyOS, Status::Supported);
    row("vkd3d low latency on old CachyOS", Feature::Vkd3dLowLatency,
        QVersionNumber(580), QVersionNumber(11, 0, 20260101), Fork::CachyOS, Status::BelowMinProton);

    row("d7vk is available on both forks (GE)", Feature::D7vk,
        QVersionNumber(580), QVersionNumber(11, 1), Fork::GE, Status::Supported);
    row("d7vk is available on both forks (CachyOS)", Feature::D7vk,
        QVersionNumber(580), QVersionNumber(11, 0), Fork::CachyOS, Status::Supported);

    // Valve's numbered Proton: each fork-gated feature is a deliberate call.
    const QVersionNumber valve11_2(11, 0, 2);
    row("d7vk is not in Valve Proton", Feature::D7vk,
        QVersionNumber(580), valve11_2, Fork::Valve, Status::WrongFork);
    row("vkd3d low latency is not in Valve Proton", Feature::Vkd3dLowLatency,
        QVersionNumber(580), valve11_2, Fork::Valve, Status::WrongFork);
    row("auto-HDR opt-out is not in Valve Proton", Feature::DisableAutoHdr,
        QVersionNumber(580), valve11_2, Fork::Valve, Status::WrongFork);
    row("descriptor heap is not in Valve Proton 11.0", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(610), valve11_2, Fork::Valve, Status::WrongFork);
    row("descriptor heap on new CachyOS", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(610), QVersionNumber(11, 0, 20260703), Fork::CachyOS, Status::Supported);
    row("descriptor heap on old CachyOS", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(610), QVersionNumber(11, 0, 20260428), Fork::CachyOS, Status::BelowMinProton);
    row("dlss upgrade is not in Valve Proton", Feature::DlssUpgrade,
        {}, valve11_2, Fork::Valve, Status::WrongFork);
    row("dlss upgrade on old GE", Feature::DlssUpgrade,
        {}, QVersionNumber(10, 25), Fork::GE, Status::BelowMinProton);
    row("dlss upgrade on any CachyOS", Feature::DlssUpgrade,
        {}, QVersionNumber(10, 0, 20250101), Fork::CachyOS, Status::Supported);
    row("dlssg mode on Valve 11.0-1", Feature::DlssgMode,
        {}, QVersionNumber(11, 0, 1), Fork::Valve, Status::BelowMinProton);
    row("dlssg mode on Valve 11.0-2", Feature::DlssgMode,
        {}, valve11_2, Fork::Valve, Status::Supported);
    row("shader extensions on Valve 11.0-1", Feature::D3D12ShaderExtensions,
        {}, QVersionNumber(11, 0, 1), Fork::Valve, Status::BelowMinProton);
    row("shader extensions on Valve 11.0-2", Feature::D3D12ShaderExtensions,
        {}, valve11_2, Fork::Valve, Status::Supported);
    row("fg preset on GE 10", Feature::FgPreset,
        {}, QVersionNumber(10, 34), Fork::GE, Status::Supported);
    row("sdl input is not in Valve Proton", Feature::PreferSdl,
        {}, valve11_2, Fork::Valve, Status::WrongFork);
    row("sdl input on GE 10-6", Feature::PreferSdl,
        {}, QVersionNumber(10, 6), Fork::GE, Status::BelowMinProton);
    row("sdl input on GE 10-7", Feature::PreferSdl,
        {}, QVersionNumber(10, 7), Fork::GE, Status::Supported);
    row("sdl input on any CachyOS", Feature::PreferSdl,
        {}, QVersionNumber(10, 0, 20250101), Fork::CachyOS, Status::Supported);
    row("no steam input is not in Valve Proton", Feature::NoSteamInput,
        {}, valve11_2, Fork::Valve, Status::WrongFork);
    row("no steam input on GE 10-8", Feature::NoSteamInput,
        {}, QVersionNumber(10, 8), Fork::GE, Status::Supported);
    row("ntsync opt-in is pointless on Proton 11", Feature::NtsyncOptIn,
        {}, valve11_2, Fork::Valve, Status::Removed);
    row("ntsync opt-in on Proton 10", Feature::NtsyncOptIn,
        {}, QVersionNumber(10, 34), Fork::GE, Status::Supported);
    row("ntsync opt-out needs Proton 11", Feature::NtsyncDisable,
        {}, QVersionNumber(10, 34), Fork::GE, Status::BelowMinProton);

    // GPU generation.
    rowGpu("smooth motion on RTX 30", Feature::SmoothMotion,
           QVersionNumber(610), {}, Fork::Unknown, GpuGeneration::Ampere, Status::UnsupportedGpu);
    rowGpu("multi frame gen on RTX 40", Feature::MultiFrameGen,
           QVersionNumber(610), QVersionNumber(11), Fork::CachyOS, GpuGeneration::Ada,
           Status::UnsupportedGpu);
    rowGpu("dynamic frame gen on RTX 40", Feature::DynamicFrameGen,
           QVersionNumber(610), valve11_2, Fork::Valve, GpuGeneration::Ada,
           Status::UnsupportedGpu);
    rowGpu("dynamic frame gen on RTX 50, Valve 11.0-2", Feature::DynamicFrameGen,
           QVersionNumber(610), valve11_2, Fork::Valve, GpuGeneration::Blackwell,
           Status::Supported);
    rowGpu("dynamic frame gen on RTX 50, Valve 11.0-1", Feature::DynamicFrameGen,
           QVersionNumber(610), QVersionNumber(11, 0, 1), Fork::Valve, GpuGeneration::Blackwell,
           Status::BelowMinProton);
    rowGpu("frame gen on RTX 40", Feature::FrameGen,
           QVersionNumber(610), {}, Fork::Unknown, GpuGeneration::Ada, Status::Supported);
    rowGpu("frame gen on RTX 20", Feature::FrameGen,
           QVersionNumber(610), {}, Fork::Unknown, GpuGeneration::Turing, Status::UnsupportedGpu);

    // DLSS overrides: DXVK-NVAPI's named DRS keys (a7d1f254, 2025-02-28).
    row("dlss overrides on Valve 9.0-4", Feature::DlssOverrides,
        {}, QVersionNumber(9, 0, 4), Fork::Valve, Status::BelowMinProton);
    row("dlss overrides on Valve 10.0-1", Feature::DlssOverrides,
        {}, QVersionNumber(10, 0, 1), Fork::Valve, Status::Supported);
    row("dlss overrides on GE 9-25", Feature::DlssOverrides,
        {}, QVersionNumber(9, 25), Fork::GE, Status::BelowMinProton);
    row("dlss overrides on GE 9-26", Feature::DlssOverrides,
        {}, QVersionNumber(9, 26), Fork::GE, Status::Supported);
    row("dlss overrides on CachyOS 9.0-20250211", Feature::DlssOverrides,
        {}, QVersionNumber(9, 0, 20250211), Fork::CachyOS, Status::BelowMinProton);
    row("dlss overrides on CachyOS 9.0-20250227", Feature::DlssOverrides,
        {}, QVersionNumber(9, 0, 20250227), Fork::CachyOS, Status::Supported);
    row("dlss overrides on Experimental", Feature::DlssOverrides,
        {}, QVersionNumber(11), Fork::Unknown, Status::Supported);
    // The named scaling-ratio keys (DXVK-NVAPI 0bcef80, 2025-05-25).
    row("scaling ratio on Valve 10.0-1", Feature::DlssScalingRatio,
        {}, QVersionNumber(10, 0, 1), Fork::Valve, Status::BelowMinProton);
    row("scaling ratio on Valve 10.0-2", Feature::DlssScalingRatio,
        {}, QVersionNumber(10, 0, 2), Fork::Valve, Status::Supported);
    row("scaling ratio on GE 10-3", Feature::DlssScalingRatio,
        {}, QVersionNumber(10, 3), Fork::GE, Status::BelowMinProton);
    row("scaling ratio on GE 10-4", Feature::DlssScalingRatio,
        {}, QVersionNumber(10, 4), Fork::GE, Status::Supported);
    row("scaling ratio on CachyOS 10.0-20250520", Feature::DlssScalingRatio,
        {}, QVersionNumber(10, 0, 20250520), Fork::CachyOS, Status::BelowMinProton);
    row("scaling ratio on CachyOS 10.0-20250601", Feature::DlssScalingRatio,
        {}, QVersionNumber(10, 0, 20250601), Fork::CachyOS, Status::Supported);
    rowGpu("super resolution on a GTX card", Feature::SuperResolution,
           QVersionNumber(610), {}, Fork::Unknown, GpuGeneration::PreTuring,
           Status::UnsupportedGpu);
    rowGpu("super resolution on RTX 20", Feature::SuperResolution,
           QVersionNumber(610), {}, Fork::Unknown, GpuGeneration::Turing, Status::Supported);
    rowGpu("ray reconstruction on a GTX card", Feature::RayReconstruction,
           QVersionNumber(610), {}, Fork::Unknown, GpuGeneration::PreTuring,
           Status::UnsupportedGpu);

    // DLSS indicator: a GE / CachyOS switch.
    row("dlss indicator is not in Valve Proton", Feature::DlssIndicator,
        {}, valve11_2, Fork::Valve, Status::WrongFork);
    row("dlss indicator on GE 10-25", Feature::DlssIndicator,
        {}, QVersionNumber(10, 25), Fork::GE, Status::BelowMinProton);
    row("dlss indicator on GE 10-26", Feature::DlssIndicator,
        {}, QVersionNumber(10, 26), Fork::GE, Status::Supported);
    row("dlss indicator on CachyOS 10.0-20250702", Feature::DlssIndicator,
        {}, QVersionNumber(10, 0, 20250702), Fork::CachyOS, Status::BelowMinProton);
    row("dlss indicator on CachyOS 10.0-20250714", Feature::DlssIndicator,
        {}, QVersionNumber(10, 0, 20250714), Fork::CachyOS, Status::Supported);

    // Wayland, and HDR riding on it.
    for (Feature f : {Feature::ProtonWayland, Feature::ProtonHdr}) {
        const QByteArray what = f == Feature::ProtonWayland ? "wayland" : "hdr";
        row((what + " is not in Valve Proton").constData(), f,
            {}, valve11_2, Fork::Valve, Status::WrongFork);
        row((what + " on GE 9-27").constData(), f,
            {}, QVersionNumber(9, 27), Fork::GE, Status::BelowMinProton);
        row((what + " on GE 10-1").constData(), f,
            {}, QVersionNumber(10, 1), Fork::GE, Status::Supported);
        row((what + " on CachyOS 9.0-20250426").constData(), f,
            {}, QVersionNumber(9, 0, 20250426), Fork::CachyOS, Status::BelowMinProton);
        row((what + " on CachyOS 10.0-20250509").constData(), f,
            {}, QVersionNumber(10, 0, 20250509), Fork::CachyOS, Status::Supported);
    }
    // GE detects HDR itself from 11-9; Wayland is still needed there.
    row("hdr on GE 11-8", Feature::ProtonHdr,
        {}, QVersionNumber(11, 8), Fork::GE, Status::Supported);
    row("hdr on GE 11-9", Feature::ProtonHdr,
        {}, QVersionNumber(11, 9), Fork::GE, Status::Unneeded);
    row("wayland on GE 11-9", Feature::ProtonWayland,
        {}, QVersionNumber(11, 9), Fork::GE, Status::Supported);
    row("hdr on CachyOS 11.0-20261015", Feature::ProtonHdr,
        {}, QVersionNumber(11, 0, 20261015), Fork::CachyOS, Status::Supported);

    // Reflex without the layer: driver 615 and DXVK-NVAPI 0.9.3 (GE 11-12).
    row("reflex on 620 + GE 11-12", Feature::Reflex,
        QVersionNumber(620, 70, 6), QVersionNumber(11, 12), Fork::GE, Status::Unneeded);
    row("reflex on 610 + GE 11-12", Feature::Reflex,
        QVersionNumber(610, 57, 4), QVersionNumber(11, 12), Fork::GE, Status::Supported);
    row("reflex on 620 + GE 11-11", Feature::Reflex,
        QVersionNumber(620, 70, 6), QVersionNumber(11, 11), Fork::GE, Status::Supported);
    // CachyOS ships the same DXVK-NVAPI build as Valve 11.0-3 from 11.0-20261005.
    row("reflex on 620 + CachyOS 11.0-20261005", Feature::Reflex,
        QVersionNumber(620, 70, 6), QVersionNumber(11, 0, 20261005), Fork::CachyOS,
        Status::Unneeded);
    row("reflex on 620 + CachyOS 11.0-20260703", Feature::Reflex,
        QVersionNumber(620, 70, 6), QVersionNumber(11, 0, 20260703), Fork::CachyOS,
        Status::Supported);
    // Valve's 11.0-3 ships a DXVK-NVAPI build that already has it.
    row("reflex on 620 + Valve 11.0-3", Feature::Reflex,
        QVersionNumber(620, 70, 6), QVersionNumber(11, 0, 3), Fork::Valve, Status::Unneeded);
    row("reflex on 620 + Valve 11.0-2", Feature::Reflex,
        QVersionNumber(620, 70, 6), valve11_2, Fork::Valve, Status::Supported);

    // vkd3d-proton 3.2 made the descriptor heap the default (GE 11-13,
    // CachyOS 11.0-20261203); GE 11-19 turns it off again on NVIDIA's driver,
    // so forcing it on is never called redundant on GE.
    row("descriptor heap on GE 11-12", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 12), Fork::GE, Status::Supported);
    row("descriptor heap on GE 11-19", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 19), Fork::GE, Status::Supported);
    row("descriptor heap on old driver + GE 11-19", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(590), QVersionNumber(11, 19), Fork::GE, Status::BelowMinDriver);
    row("descriptor heap on CachyOS 11.0-20261203", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 0, 20261203), Fork::CachyOS, Status::Unneeded);
    row("descriptor heap on CachyOS 11.0-20261015", Feature::Vkd3dDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 0, 20261015), Fork::CachyOS, Status::Supported);
    row("no descriptor heap on GE 11-12", Feature::Vkd3dNoDescriptorHeap,
        {}, QVersionNumber(11, 12), Fork::GE, Status::BelowMinProton);
    row("no descriptor heap on GE 11-13", Feature::Vkd3dNoDescriptorHeap,
        {}, QVersionNumber(11, 13), Fork::GE, Status::Supported);
    row("no descriptor heap on 620 + GE 11-17", Feature::Vkd3dNoDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 17), Fork::GE, Status::Supported);
    row("no descriptor heap on 620 + GE 11-19", Feature::Vkd3dNoDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 19), Fork::GE, Status::Unneeded);
    // No NVIDIA driver known (NVK, AMD, or not probed yet): GE keeps the heap.
    row("no descriptor heap without NVIDIA driver + GE 11-19", Feature::Vkd3dNoDescriptorHeap,
        {}, QVersionNumber(11, 19), Fork::GE, Status::Supported);
    row("no descriptor heap on 620 + CachyOS 11.0-20261203", Feature::Vkd3dNoDescriptorHeap,
        QVersionNumber(620), QVersionNumber(11, 0, 20261203), Fork::CachyOS, Status::Supported);
    row("no descriptor heap on CachyOS 11.0-20261015", Feature::Vkd3dNoDescriptorHeap,
        {}, QVersionNumber(11, 0, 20261015), Fork::CachyOS, Status::BelowMinProton);
    row("no descriptor heap is not in Valve Proton", Feature::Vkd3dNoDescriptorHeap,
        {}, QVersionNumber(11, 0, 3), Fork::Valve, Status::WrongFork);

    // D7VK is GE's default from 11-14; CachyOS still needs the switch.
    row("d7vk on GE 11-13", Feature::D7vk,
        {}, QVersionNumber(11, 13), Fork::GE, Status::Supported);
    row("d7vk on GE 11-14", Feature::D7vk,
        {}, QVersionNumber(11, 14), Fork::GE, Status::Unneeded);
    row("d7vk on new CachyOS", Feature::D7vk,
        {}, QVersionNumber(11, 0, 20261015), Fork::CachyOS, Status::Supported);

    // The NGX updater needs the driver's nvngx_update.exe, from R620.
    row("ngx updater on 615", Feature::NgxUpdater,
        QVersionNumber(615, 78, 8), {}, Fork::Unknown, Status::BelowMinDriver);
    row("ngx updater on 620", Feature::NgxUpdater,
        QVersionNumber(620, 70, 6), {}, Fork::Unknown, Status::Supported);

    // DXVK_NO_HDR: CachyOS's auto-HDR, and GE's from 11-9.
    row("disable auto-hdr on GE 11-8", Feature::DisableAutoHdr,
        {}, QVersionNumber(11, 8), Fork::GE, Status::BelowMinProton);
    row("disable auto-hdr on GE 11-9", Feature::DisableAutoHdr,
        {}, QVersionNumber(11, 9), Fork::GE, Status::Supported);
    row("disable auto-hdr is not in Valve Proton", Feature::DisableAutoHdr,
        {}, valve11_2, Fork::Valve, Status::WrongFork);

    // GE 11-12 only.
    for (Feature f : {Feature::ForceHdr, Feature::StreamlineUpgrade}) {
        const QByteArray what = f == Feature::ForceHdr ? "force hdr" : "streamline upgrade";
        row((what + " on GE 11-11").constData(), f,
            {}, QVersionNumber(11, 11), Fork::GE, Status::BelowMinProton);
        row((what + " on GE 11-12").constData(), f,
            {}, QVersionNumber(11, 12), Fork::GE, Status::Supported);
        row((what + " is not in CachyOS").constData(), f,
            {}, QVersionNumber(11, 0, 20261015), Fork::CachyOS, Status::WrongFork);
    }

    row("hdr wsi layer before driver 595", Feature::HdrWsiLayer,
        QVersionNumber(590), {}, Fork::Unknown, Status::Supported);
    row("hdr wsi layer from driver 595", Feature::HdrWsiLayer,
        QVersionNumber(595, 45, 4), {}, Fork::Unknown, Status::Unneeded);

    // The whole point of the policy: nothing known, nothing said.
    row("nothing known", Feature::Vkd3dDescriptorHeap,
        {}, {}, Fork::Unknown, Status::Supported);
}

void TstFeatureGate::realFeatures()
{
    QFETCH(int, feature);
    QFETCH(QVersionNumber, driver);
    QFETCH(QVersionNumber, proton);
    QFETCH(int, fork);
    QFETCH(int, gpu);
    QFETCH(int, expected);

    Context ctx;
    ctx.gpu = GpuGeneration(gpu);
    ctx.driver = driver;
    ctx.proton = proton;
    ctx.protonKnown = !proton.isNull();
    ctx.fork = Fork(fork);

    const Result r = evaluate(requirementFor(Feature(feature)), ctx);
    QCOMPARE(int(r.status), expected);
    if (r.status != Status::Supported) {
        QVERIFY2(!r.message.isEmpty(), "a warning without a message tells the user nothing");
    }
}

QTEST_MAIN(TstFeatureGate)
#include "tst_featuregate.moc"
