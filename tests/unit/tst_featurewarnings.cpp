// FeatureWarnings turns a game's settings into the lines of the panel's warning
// banner and the CLI's featureWarnings. It replaced a check that read the
// panel's controls, so the first group of tests pins the texts and the
// conditions the banner already had: a user must not notice the move. The
// rest covers what the controls could never tell — a native game seen from
// the CLI, a machine without NVIDIA, a Proton too old for the overrides.

#include <QTest>

#include "utils/FeatureWarnings.h"
#include "utils/GpuInfoCache.h"

using namespace FeatureGate;

class TstFeatureWarnings : public QObject
{
    Q_OBJECT

private slots:
    void nothingOnSaysNothing();
    void keepsTheBannerTexts();
    void nativeGameSkipsProtonOnlyOptions();
    void frameGenDetailsNeedTheOverride();
    void fgPresetCIsFlaggedAsBeta();
    void dynamicFrameGenIsFlagged();
    void hdrIsUnneededOnNewGe();
    void forceHdrNeedsWayland();
    void reflexIsUnneededWithoutLayer();
    void descriptorHeapFollowsVkd3d32();
    void missingVendorIsOneLine();
    void oldProtonIsOneOverridesLine();
    void linesFollowTheTabs();
    void customScalingNeedsANewerProton();
    void inputForUsesTheResolvedProton();
};

namespace {

FeatureWarnings::Input valve(int major, int minor, int patch)
{
    FeatureWarnings::Input in;
    in.gate.proton = QVersionNumber(major, minor, patch);
    in.gate.protonKnown = true;
    in.gate.fork = Fork::Valve;
    return in;
}

}  // namespace

void TstFeatureWarnings::nothingOnSaysNothing()
{
    FeatureWarnings::Input in = valve(9, 0, 4);
    in.gate.vendors = {GpuVendor::AMD};
    in.hybrid = GPUDetector::HybridGpu::No;
    QVERIFY(FeatureWarnings::collect(DLSSSettings(), in).isEmpty());
}

void TstFeatureWarnings::keepsTheBannerTexts()
{
    DLSSSettings s;
    s.protonPreferSdl = true;
    s.protonUseNTSync = true;
    s.enableSmoothMotion = true;
    s.fgOverride = true;
    s.enablePrimeRenderOffload = true;

    FeatureWarnings::Input in = valve(11, 0, 2);
    in.hybrid = GPUDetector::HybridGpu::No;

    QCOMPARE(FeatureWarnings::collect(s, in), (QStringList{
        "PRIME Render Offload: no hybrid iGPU + dGPU setup detected — "
        "this option has no effect on this system",
        "Smooth Motion + DLSS Frame Generation: NVIDIA advises against using both — "
        "Smooth Motion is meant for games without frame generation of their own",
        "NTSync: no longer available beyond Proton 10 — NTSync is on by default from "
        "Proton 11 — forcing it does nothing",
        "Controller via SDL: Valve's Proton has no SDL input switch — use "
        "Proton-CachyOS or GE-Proton",
    }));
}

void TstFeatureWarnings::nativeGameSkipsProtonOnlyOptions()
{
    DLSSSettings s;
    s.protonPreferSdl = true;      // Proton-only
    s.srOverride = true;           // DXVK-NVAPI, Proton-only
    s.fgOverride = true;
    s.enableSmoothMotion = true;   // driver level: reaches a native game too

    FeatureWarnings::Input in = valve(9, 0, 4);
    in.gate.driver = QVersionNumber(550);
    in.nativeLinux = true;

    const QStringList lines = FeatureWarnings::collect(s, in);
    QCOMPARE(lines.size(), 1);
    QVERIFY(lines.first().startsWith(QStringLiteral("Smooth Motion: NVIDIA driver")));
}

void TstFeatureWarnings::frameGenDetailsNeedTheOverride()
{
    // Multi-frame count and mode survive in the settings with the override
    // off; they reach nothing then, and the banner never checked them.
    DLSSSettings s;
    s.fgMultiFrameCount = 3;
    s.fgMode = QStringLiteral("DYNAMIC");
    s.fgPreset = QStringLiteral("RENDER_PRESET_B");

    FeatureWarnings::Input in = valve(10, 0, 3);
    in.gate.gpu = GpuGeneration::Ampere;
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());

    s.fgOverride = true;
    const QStringList lines = FeatureWarnings::collect(s, in);
    QVERIFY(lines.contains(QStringLiteral(
        "Multi-Frame Generation (3x–6x): Multi-Frame Generation needs an RTX 50 GPU")));
    QVERIFY(lines.contains(QStringLiteral(
        "Dynamic Frame Generation: Dynamic Multi-Frame Generation needs an RTX 50 GPU")));
}

void TstFeatureWarnings::fgPresetCIsFlaggedAsBeta()
{
    // Preset C passes every gate; the line says the DLL may not know it.
    const QString hint = QStringLiteral(
        "FG Preset C: a beta model — which DLSS Frame Generation version supports "
        "it is not yet known; a DLL without it uses its default preset (check "
        "with the DLSS indicator)");

    DLSSSettings s;
    s.fgPreset = QStringLiteral("RENDER_PRESET_C");
    FeatureWarnings::Input in = valve(10, 0, 3);
    in.gate.gpu = GpuGeneration::Blackwell;
    QVERIFY(!FeatureWarnings::collect(s, in).contains(hint));   // override off

    s.fgOverride = true;
    QVERIFY(FeatureWarnings::collect(s, in).contains(hint));

    s.fgPreset = QStringLiteral("RENDER_PRESET_B");
    QVERIFY(!FeatureWarnings::collect(s, in).contains(hint));

    s.fgPreset = QStringLiteral("RENDER_PRESET_C");
    in.nativeLinux = true;                                       // override is inert
    QVERIFY(!FeatureWarnings::collect(s, in).contains(hint));
}

void TstFeatureWarnings::dynamicFrameGenIsFlagged()
{
    const QString hint = QStringLiteral(
        "FG Mode Dynamic: may not work under Proton yet — DXVK-NVAPI lacks functions "
        "it needs; a fixed Multi-Frame Count is the reliable choice");

    DLSSSettings s;
    s.fgMode = QStringLiteral("DYNAMIC");
    FeatureWarnings::Input in = valve(11, 0, 3);
    in.gate.gpu = GpuGeneration::Blackwell;
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());          // override off

    s.fgOverride = true;
    QCOMPARE(FeatureWarnings::collect(s, in), QStringList{hint});

    in.gate.gpu = GpuGeneration::Ada;                            // the gate already says it
    QCOMPARE(FeatureWarnings::collect(s, in).size(), 1);
    QVERIFY(!FeatureWarnings::collect(s, in).contains(hint));

    in.gate.gpu = GpuGeneration::Blackwell;
    s.fgMode = QStringLiteral("AUTO");
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());

    s.fgMode = QStringLiteral("DYNAMIC");
    in.nativeLinux = true;                                       // override is inert
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());
}

void TstFeatureWarnings::hdrIsUnneededOnNewGe()
{
    const QString line = QStringLiteral(
        "HDR: not needed from GE-Proton 11-9, which detects HDR per monitor by itself "
        "— Wayland and HDR enabled in the desktop are enough; GE recommends leaving "
        "PROTON_ENABLE_HDR off (use Force HDR if a game offers no HDR)");

    DLSSSettings s;
    s.enableProtonWayland = true;
    s.enableProtonHDR = true;

    FeatureWarnings::Input in;
    in.gate.protonKnown = true;
    in.gate.fork = Fork::GE;
    in.gate.proton = QVersionNumber(11, 9);
    QCOMPARE(FeatureWarnings::collect(s, in), QStringList{line});

    in.gate.proton = QVersionNumber(11, 8);
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());

    in.gate.proton = QVersionNumber(11, 9);
    in.nativeLinux = true;                  // Proton-only variable, nothing reads it
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());
}

void TstFeatureWarnings::forceHdrNeedsWayland()
{
    const QString line = QStringLiteral(
        "Force HDR: only affects Proton's Wayland driver — enable Wayland "
        "(PROTON_ENABLE_WAYLAND) as well");

    DLSSSettings s;
    s.forceProtonHDR = true;

    FeatureWarnings::Input in;
    in.gate.protonKnown = true;
    in.gate.fork = Fork::GE;
    in.gate.proton = QVersionNumber(11, 12);
    QCOMPARE(FeatureWarnings::collect(s, in), QStringList{line});

    s.enableProtonWayland = true;
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());

    // On a fork without the switch, one line about that — not a second one.
    s.enableProtonWayland = false;
    in.gate.fork = Fork::CachyOS;
    in.gate.proton = QVersionNumber(11, 0, 20261015);
    const QStringList lines = FeatureWarnings::collect(s, in);
    QCOMPARE(lines.size(), 1);
    QVERIFY(lines.first().startsWith(QStringLiteral("Force HDR: PROTON_FORCE_HDR is GE-Proton only")));
}

void TstFeatureWarnings::reflexIsUnneededWithoutLayer()
{
    DLSSSettings s;
    s.enableReflex = true;

    FeatureWarnings::Input in;
    in.gate.protonKnown = true;
    in.gate.fork = Fork::GE;
    in.gate.proton = QVersionNumber(11, 12);
    in.gate.driver = QVersionNumber(620, 70, 6);
    QCOMPARE(FeatureWarnings::collect(s, in), QStringList{QStringLiteral(
        "Reflex: not needed with NVIDIA driver ≥ 615 and DXVK-NVAPI ≥ 0.9.3 "
        "(GE-Proton ≥ 11-12, Proton ≥ 11.0-3, Proton-CachyOS ≥ 11.0-20261005) — "
        "Reflex works without the Vulkan layer there (detected 620.70.6)")});

    in.gate.driver = QVersionNumber(610, 57, 4);
    QVERIFY(FeatureWarnings::collect(s, in).isEmpty());
}

void TstFeatureWarnings::descriptorHeapFollowsVkd3d32()
{
    FeatureWarnings::Input in;
    in.gate.protonKnown = true;
    in.gate.driver = QVersionNumber(620, 70, 6);

    // Forcing the heap on where it is already the default.
    DLSSSettings on;
    on.enableVkd3dDescriptorHeap = true;
    in.gate.fork = Fork::CachyOS;
    in.gate.proton = QVersionNumber(11, 0, 20261203);
    QCOMPARE(FeatureWarnings::collect(on, in), QStringList{QStringLiteral(
        "VKD3D Descriptor Heap: not needed on Proton-CachyOS ≥ 11.0-20261203 — "
        "vkd3d-proton 3.2 uses the descriptor heap by default there")});
    // GE 11-19 turns it off on NVIDIA; PROTON_VKD3D_DESCRIPTOR_HEAP brings it back.
    in.gate.fork = Fork::GE;
    in.gate.proton = QVersionNumber(11, 19);
    QVERIFY(FeatureWarnings::collect(on, in).isEmpty());

    // The opt-out where GE already does it on NVIDIA's driver.
    DLSSSettings off;
    off.disableVkd3dDescriptorHeap = true;
    QCOMPARE(FeatureWarnings::collect(off, in), QStringList{QStringLiteral(
        "VKD3D Descriptor Heap off: not needed on GE-Proton ≥ 11-19 with NVIDIA's "
        "driver — GE turns the descriptor heap off there itself (vkd3d-proton#2872) "
        "(detected 620.70.6)")});
    in.gate.proton = QVersionNumber(11, 17);
    QVERIFY(FeatureWarnings::collect(off, in).isEmpty());

    // The opt-out where no vkd3d-proton reads it yet.
    in.gate.fork = Fork::CachyOS;
    in.gate.proton = QVersionNumber(11, 0, 20261015);
    QCOMPARE(FeatureWarnings::collect(off, in), QStringList{QStringLiteral(
        "VKD3D Descriptor Heap off: no_descriptor_heap needs vkd3d-proton 3.2 "
        "(GE-Proton ≥ 11-13, Proton-CachyOS ≥ 11.0-20261203)")});
    in.gate.fork = Fork::Valve;
    in.gate.proton = QVersionNumber(11, 0, 3);
    QCOMPARE(FeatureWarnings::collect(off, in), QStringList{QStringLiteral(
        "VKD3D Descriptor Heap off: only vkd3d-proton 3.2 reads no_descriptor_heap — "
        "currently GE-Proton ≥ 11-13 and Proton-CachyOS ≥ 11.0-20261203; elsewhere "
        "the heap is off by default anyway")});

    // Both set: only the opt-out is written, so only the opt-out is judged.
    off.enableVkd3dDescriptorHeap = true;
    QCOMPARE(FeatureWarnings::collect(off, in).size(), 1);
}

void TstFeatureWarnings::missingVendorIsOneLine()
{
    DLSSSettings s;
    s.srOverride = true;
    s.fgOverride = true;
    s.enableReflex = true;
    s.protonPreferSdl = true;      // vendor-neutral: unaffected

    FeatureWarnings::Input in;
    in.gate.vendors = {GpuVendor::AMD};

    QCOMPARE(FeatureWarnings::collect(s, in), (QStringList{
        "No NVIDIA GPU detected — these options have no effect: Reflex, DLSS overrides, "
        "Super Resolution, Frame Generation",
    }));
}

void TstFeatureWarnings::oldProtonIsOneOverridesLine()
{
    DLSSSettings s;
    s.srOverride = true;
    s.rrOverride = true;

    QCOMPARE(FeatureWarnings::collect(s, valve(9, 0, 4)), (QStringList{
        "DLSS overrides: DLSS overrides need DXVK-NVAPI's named DRS settings "
        "(Valve Proton ≥ 10.0-1, GE-Proton ≥ 9-26, Proton-CachyOS ≥ 9.0-20250227)",
    }));
    QVERIFY(FeatureWarnings::collect(s, valve(10, 0, 1)).isEmpty());
}

void TstFeatureWarnings::linesFollowTheTabs()
{
    DLSSSettings s;
    s.showIndicator = true;        // General
    s.enableProtonHDR = true;      // HDR
    s.protonNoSteamInput = true;   // Proton

    const QStringList lines = FeatureWarnings::collect(s, valve(11, 0, 2));
    QCOMPARE(lines.size(), 3);
    QVERIFY(lines.at(0).startsWith(QStringLiteral("DLSS Indicator: Valve's Proton")));
    QVERIFY(lines.at(1).startsWith(QStringLiteral("HDR: Valve's Proton has no Wayland switch")));
    QVERIFY(lines.at(2).startsWith(QStringLiteral("Controller without Steam Input:")));
}

void TstFeatureWarnings::customScalingNeedsANewerProton()
{
    DLSSSettings s;
    s.srOverride = true;
    s.srMode = QStringLiteral("CUSTOM");
    s.srScalingRatio = 75;

    QCOMPARE(FeatureWarnings::collect(s, valve(10, 0, 1)), (QStringList{
        "Custom scaling ratio: a custom scaling ratio needs DXVK-NVAPI's named key "
        "(Valve Proton ≥ 10.0-2, GE-Proton ≥ 10-4, Proton-CachyOS ≥ 10.0-20250601)",
    }));
    QVERIFY(FeatureWarnings::collect(s, valve(10, 0, 3)).isEmpty());

    // Any other mode writes no ratio, so there is nothing to warn about.
    s.srMode = QStringLiteral("QUALITY");
    QVERIFY(FeatureWarnings::collect(s, valve(10, 0, 1)).isEmpty());

    // Ray Reconstruction counts the same.
    DLSSSettings rr;
    rr.rrOverride = true;
    rr.rrMode = QStringLiteral("CUSTOM");
    QCOMPARE(FeatureWarnings::collect(rr, valve(10, 0, 1)).size(), 1);
}

void TstFeatureWarnings::inputForUsesTheResolvedProton()
{
    GpuFacts gpu;
    gpu.driver = QVersionNumber(615, 71, 9);
    gpu.generation = GpuGeneration::Blackwell;
    gpu.vendors = {GpuVendor::NVIDIA};
    gpu.hybrid = GPUDetector::HybridGpu::Yes;

    CompatToolResolver::ToolInfo proton;
    proton.path = QStringLiteral("/steam/compatibilitytools.d/GE-Proton10-26");
    proton.kind = CompatToolResolver::Kind::GE;
    proton.version = QVersionNumber(10, 26);

    Game game(QStringLiteral("1001"), QStringLiteral("Test"), QStringLiteral("Steam"));
    game.setIsNativeLinux(true);

    const FeatureWarnings::Input in = FeatureWarnings::inputFor(gpu, proton, game);
    QCOMPARE(in.gate.driver, gpu.driver);
    QCOMPARE(in.gate.gpu, GpuGeneration::Blackwell);
    QCOMPARE(in.gate.vendors, gpu.vendors);
    QCOMPARE(in.gate.fork, Fork::GE);
    QCOMPARE(in.gate.proton, QVersionNumber(10, 26));
    QVERIFY(in.gate.protonKnown);
    QCOMPARE(in.hybrid, GPUDetector::HybridGpu::Yes);
    QVERIFY(in.nativeLinux);

    // No Proton resolved: nothing about it is assumed.
    const FeatureWarnings::Input none =
        FeatureWarnings::inputFor(gpu, CompatToolResolver::ToolInfo(), game);
    QVERIFY(!none.gate.protonKnown);
    QCOMPARE(none.gate.fork, Fork::Unknown);
}

QTEST_MAIN(TstFeatureWarnings)
#include "tst_featurewarnings.moc"
