#include "ProjectBuildingAssemblyPlan.h"
#include <algorithm>
#include <cmath>

namespace ProjectBuildingAssembly
{
    bool Build(const FInput& I, FPlan& Out, std::string& Error)
    {
        Out = {};
        Error.clear();
        const auto& K=I.Kit;
        const auto Positive=[](double V){return std::isfinite(V) && V>0;};
        if (I.FeatureId.empty() || I.FeatureId.size()>256 || !Positive(I.Width) || !Positive(I.Depth) ||
            !Positive(I.Height) || I.Width>1000 || I.Depth>1000 || I.Height>300 ||
            !std::isfinite(I.SupportSpan) || I.SupportSpan<0 || !std::isfinite(K.MaximumSupportSpan) ||
            K.MaximumSupportSpan<0 || I.SupportSpan>K.MaximumSupportSpan ||
            !Positive(K.PanelWidth) || K.PanelWidth<.25 || !Positive(K.FloorHeight) || K.FloorHeight<1 ||
            !Positive(K.WallThickness) || K.WallThickness>=std::min(I.Width,I.Depth)/3 ||
            !Positive(K.SlabThickness) || K.SlabThickness>=I.Height/4 ||
            !std::isfinite(K.FoundationEmbed) || K.FoundationEmbed<0 || K.FoundationEmbed>1 ||
            K.WindowEvery<1 || K.MaximumInstances<4 || K.MaximumInstances>65536)
        {Error="Unsupported modular dimensions or terrain support envelope";return false;}
        const int Floors=std::max(1,static_cast<int>(std::floor(I.Height/K.FloorHeight+.5)));
        const double Step=I.Height/Floors;
        const int NX=static_cast<int>(std::ceil(I.Width/K.PanelWidth));
        const int NY=static_cast<int>(std::ceil(I.Depth/K.PanelWidth));
        if (K.EntranceBay < 0 || K.EntranceBay >= NX)
        { Error = "Entrance bay is outside the fitted facade"; return false; }
        if (Step<=K.SlabThickness*2 || Floors*(2*NX+2*NY)+Floors+1>K.MaximumInstances)
        {Error="Modular layout exceeds its finite floor or instance capacity";return false;}
        FPlan Candidate; Candidate.Floors=Floors;
        Candidate.EntranceWidth = I.Width / NX;
        Candidate.EntranceCenter = (K.EntranceBay + .5) * Candidate.EntranceWidth;
        const auto Add=[&](EPart Part,double X,double Y,double Z,double W,double D,double H,double Yaw=0.)
            {Candidate.Instances.push_back({Part,X,Y,Z,W,D,H,Yaw});};
        const double Bottom=-I.SupportSpan-K.FoundationEmbed;
        Add(EPart::Floor,I.Width/2,I.Depth/2,(Bottom+K.SlabThickness)/2,
            I.Width,I.Depth,K.SlabThickness-Bottom);
        for (int Floor=0;Floor<Floors;++Floor)
        {
            if (Floor>0) Add(EPart::Floor,I.Width/2,I.Depth/2,Floor*Step+K.SlabThickness/2,
                I.Width,I.Depth,K.SlabThickness);
            const double Low=Floor*Step+K.SlabThickness;
            const double High=(Floor+1)*Step-(Floor==Floors-1 ? K.SlabThickness : 0.);
            for (int Side=0;Side<4;++Side)
            {
                const bool AlongY = Side % 2 != 0;
                const int Count = AlongY ? NY : NX;
                const double CrossStation = Side == 1 ? I.Width - K.WallThickness / 2 :
                    Side == 2 ? I.Depth - K.WallThickness / 2 : K.WallThickness / 2;
                const auto AddRun = [&](int FirstBay, int EndBay)
                {
                    if (FirstBay == EndBay) return;
                    const auto& Run = Candidate.Facades.emplace_back(FFacadeRun{
                        AlongY, FirstBay, EndBay - FirstBay, CrossStation, (Low + High) / 2,
                        (AlongY ? I.Depth : I.Width) / Count, K.WallThickness, High - Low});
                    for (int Panel = FirstBay; Panel < EndBay; ++Panel)
                    {
                        const EPart Part = Panel % K.WindowEvery == 0 ? EPart::Window : EPart::Wall;
                        const double Station = (Panel + .5) * Run.BayWidth;
                        Add(Part, Run.AlongY ? Run.CrossStation : Station, Run.AlongY ? Station : Run.CrossStation,
                            Run.CenterZ, Run.BayWidth, Run.Thickness, Run.Height, Run.AlongY ? 90. : 0.);
                    }
                };
                if (Floor == 0 && Side == 0)
                {
                    AddRun(0, K.EntranceBay);
                    AddRun(K.EntranceBay + 1, Count);
                }
                else AddRun(0, Count);
            }
        }
        Add(EPart::Roof,I.Width/2,I.Depth/2,I.Height-K.SlabThickness/2,
            I.Width,I.Depth,K.SlabThickness);
        Out=std::move(Candidate);
        return true;
    }

    bool FitEntrance(const FInput& Input, double ThresholdGround, double GroundLow, double GroundHigh, double MaxGrade, FPlan& Plan, std::string& Error)
    {
        const double Floor = Input.Kit.SlabThickness;
        const double Riser = (Floor - GroundLow) / 3;
        const double Base = GroundLow - Input.Kit.FoundationEmbed;
        if (Plan.EntranceAccess != EEntranceAccess::Unfitted || Plan.Instances.empty() || Plan.EntranceWidth <= 0 ||
            !std::isfinite(ThresholdGround) || !std::isfinite(GroundLow) || !std::isfinite(GroundHigh) || GroundHigh < GroundLow ||
            !std::isfinite(MaxGrade) || MaxGrade < 0 || MaxGrade > .25 || ThresholdGround > Floor)
        {
            Error = "Unsupported entrance approach";
            return false;
        }
        // Direct access is qualified for a walking capsule with a 45 cm step at the center of the entrance.
        if (Floor - ThresholdGround <= .45)
        {
            Plan.EntranceAccess = EEntranceAccess::Direct;
            return true;
        }
        if (GroundHigh >= GroundLow + Riser || Riser <= 0 || Riser > .30 ||
            Plan.Instances.size() + 2 > static_cast<size_t>(Input.Kit.MaximumInstances))
        {
            Error = "Entrance outside the supported two-tread approach";
            return false;
        }
        Plan.EntranceAccess = EEntranceAccess::Steps;
        for (int Tread = 1; Tread <= 2; ++Tread)
        {
            const double Top = GroundLow + Tread * Riser;
            Plan.Instances.push_back({EPart::Floor, Plan.EntranceCenter, (Tread - 2.5) * EntranceTreadDepth,
                (Top + Base) / 2, Plan.EntranceWidth, EntranceTreadDepth, Top - Base});
        }
        return true;
    }
}
