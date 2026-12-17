#pragma once
#include <array>
#include <string>
#include <vector>

// The layout core has no engine dependency so the same code runs in fast host tests.
namespace ProjectBuildingAssembly
{
    enum class EPart { Wall, Window, Floor, Roof };
    struct FModuleReference
    {
        std::string ObjectPath;
        std::string Revision;
    };
    struct FKit
    {
        double PanelWidth = 2.0;
        double FloorHeight = 3.0;
        double WallThickness = 0.18;
        double SlabThickness = 0.15;
        double FoundationEmbed = 0.1;
        double MaximumSupportSpan = 0.5;
        std::array<FModuleReference, 4> Modules;
        int WindowEvery = 2;
        int MaximumInstances = 4096;
        int EntranceBay = 0;
    };
    struct FInput
    {
        std::string FeatureId;
        double Width = 0, Depth = 0, Height = 0, SupportSpan = 0;
        FKit Kit;
    };
    struct FInstance
    {
        EPart Part = EPart::Wall;
        double X = 0, Y = 0, Z = 0, Width = 0, Depth = 0, Height = 0, Yaw = 0;
        bool operator==(const FInstance&) const = default;
    };
    // Metres in the building frame. Bay indices retain their position across an opening.
    struct FFacadeRun
    {
        bool AlongY = false;
        int FirstBay = 0, BayCount = 0;
        double CrossStation = 0, CenterZ = 0, BayWidth = 0, Thickness = 0, Height = 0;
        bool operator==(const FFacadeRun&) const = default;
    };
    enum class EEntranceAccess { Unfitted, Direct, Steps };
    struct FPlan
    {
        std::vector<FInstance> Instances;
        int Floors = 0;
        EEntranceAccess EntranceAccess = EEntranceAccess::Unfitted;
        double EntranceCenter = 0, EntranceWidth = 0;
        std::vector<FFacadeRun> Facades;
        bool operator==(const FPlan&) const = default;
    };
    PROJECTBUILDINGASSEMBLY_API bool Build(const FInput& Input, FPlan& Out, std::string& Error);
    // Depth reserved in front of the opening for two treads and clear ground at their foot, in metres.
    inline constexpr double EntranceTreadDepth = .65;
    inline constexpr double EntranceApproachDepth = 4 * EntranceTreadDepth;
    PROJECTBUILDINGASSEMBLY_API bool FitEntrance(const FInput& Input, double ThresholdGround, double GroundLow, double GroundHigh, double MaxGrade,
        FPlan& Plan, std::string& Error);
}
