#include "ProjectBuildingAssemblyPlan.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace ProjectBuildingAssembly;
static void Require(bool Value, const char* Message) { if (!Value) throw std::runtime_error(Message); }
static void PrintFacadeControl(const FInput& Input)
{
    FPlan Plan;
    std::string Error;
    const bool Accepted = Build(Input, Plan, Error);
    std::cout << std::setprecision(17) << "case " << Input.FeatureId << ' ' << Input.Kit.WindowEvery
              << ' ' << Accepted << ' ' << Plan.Floors << ' ' << Plan.Instances.size() << '\n';
    for (const FFacadeRun& Run : Plan.Facades)
        std::cout << "span " << Run.FirstBay << ' ' << Run.BayCount << ' ' << (Run.AlongY ? 90 : 0)
                  << ' ' << Run.CrossStation << ' ' << Run.CenterZ << ' ' << Run.BayWidth << ' '
                  << Run.Thickness << ' ' << Run.Height << '\n';
    for (const FInstance& Part : Plan.Instances)
    {
        if (Part.Part != EPart::Wall && Part.Part != EPart::Window) continue;
        std::cout << (Part.Part == EPart::Wall ? "wall" : "window") << ' ' << Part.X << ' ' << Part.Y
                  << ' ' << Part.Z << ' ' << Part.Width << ' ' << Part.Depth << ' ' << Part.Height
                  << ' ' << Part.Yaw << '\n';
    }
}

int main(int argc, char** argv)
{
    try
    {
        // Dimensions retain Manhattan way/250440683's source-shaped rectangle.
        FInput Input; Input.FeatureId = "alis:osm:way:250440683";
        Input.Width = 15.7706190658; Input.Depth = 5.3121967318;
        Input.Height = 7.5; Input.SupportSpan = 0.1;
        if (argc == 2 && std::string(argv[1]) == "--facade-control")
        {
            PrintFacadeControl(Input);
            Input.FeatureId = "synthetic-rectangle";
            Input.Width = 9.2; Input.Depth = 4.1; Input.Height = 5.8;
            Input.Kit.WindowEvery = 3;
            PrintFacadeControl(Input);
            Input.FeatureId = "over-budget";
            Input.Kit.MaximumInstances = 4;
            PrintFacadeControl(Input);
            return 0;
        }
        FPlan Plan, Cold; std::string Error;
        Require(Build(Input, Plan, Error), "Captured building must produce a modular layout");
        Require(Build(Input, Cold, Error) && Plan == Cold, "Cold layout must be deterministic");
        Require(Plan.Floors == 3, "The source height must produce three bounded floors");
        Require(Plan.Facades.size() == 12 && Plan.Facades.front().FirstBay == 1 &&
                Plan.Facades.front().BayCount == 7, "Ground facade must reserve its first bay");
        auto Narrow = Input;
        Narrow.Width = 1.5;
        Require(Build(Narrow, Cold, Error) && Cold.Facades.size() == 11,
                "A one-bay entrance consumes the whole ground facade");
        for (EPart Part : {EPart::Wall, EPart::Window, EPart::Floor, EPart::Roof})
            Require(std::any_of(Plan.Instances.begin(), Plan.Instances.end(), [&](const auto& P){return P.Part == Part;}), "Every reusable part family must participate");
        for (const auto& P : Plan.Instances)
        {
            const bool AlongY = P.Yaw == 90;
            const double DX = AlongY ? P.Depth : P.Width, DY = AlongY ? P.Width : P.Depth;
            Require(P.X-DX/2 >= -1e-9 && P.X+DX/2 <= Input.Width+1e-9, "Part exceeds admitted width");
            Require(P.Y-DY/2 >= -1e-9 && P.Y+DY/2 <= Input.Depth+1e-9, "Part exceeds admitted depth");
            Require(P.Z+P.Height/2 <= Input.Height+1e-9, "Part exceeds admitted source height");
            Require(P.Width>0 && P.Depth>0 && P.Height>0, "Part dimensions must be positive");
        }
        const double Step=Input.Height/Plan.Floors;
        for (int Floor=1;Floor<Plan.Floors;++Floor)
        {
            const auto Slab=std::find_if(Plan.Instances.begin(),Plan.Instances.end(),[&](const auto& P)
                {return P.Part==EPart::Floor && P.Z>Floor*Step-1e-6 && P.Z<(Floor+1)*Step;});
            Require(Slab!=Plan.Instances.end(),"Each story has a floor slab");
            Require(std::abs(Slab->Z-Slab->Height/2-Floor*Step)<1e-9,"Slab bottom must meet previous story wall top");
            Require(std::abs(Slab->Z+Slab->Height/2-Floor*Step-Input.Kit.SlabThickness)<1e-9,"Slab top must meet next story wall bottom");
        }
        Cold = Plan;
        Require(FitEntrance(Input, -.29, -.6, -.2, .1, Cold, Error) && Cold.EntranceAccess == EEntranceAccess::Direct &&
                Cold.Instances == Plan.Instances, "A walkable threshold preserves the original shell");
        Cold = Plan;
        Require(!FitEntrance(Input, -.55, -.6, .05, .1, Cold, Error) && Cold == Plan, "High ground refuses both treads");
        Require(!FitEntrance(Input, -.55, -.6, -.5, .26, Cold, Error) && Cold == Plan, "A steep approach refuses both treads");
        Require(FitEntrance(Input, -.55, -.6, -.5, .1, Cold, Error) && Cold.Instances.size() == Plan.Instances.size()+2,
                "An admitted approach adds two floor modules");
        const auto Steps = Cold;
        Require(!FitEntrance(Input, -.55, -.6, -.5, .1, Cold, Error) && Cold == Steps, "Repeated fitting preserves existing steps");
        auto Changed = Input; Changed.Kit.WindowEvery = 3;
        Require(Build(Changed, Cold, Error) && !(Plan == Cold), "Kit change must regenerate layout");
        Changed = Input;
        Changed.Kit.EntranceBay = 2;
        Require(Build(Changed, Cold, Error) && Plan.Instances.size() == Cold.Instances.size() &&
                Cold.Facades[0].FirstBay == 0 && Cold.Facades[0].BayCount == 2 && Cold.Facades[1].FirstBay == 3,
                "Changing the entrance bay must split the ground facade without shifting or dropping other bays");
        Changed.Width = 50;
        Changed.Kit.FloorHeight = 12;
        Changed.Kit.EntranceBay = 21;
        Require(Build(Changed, Cold, Error), "A 25-bay hall supports entrance 21");
        Changed.Width = Input.Width;
        Require(!Build(Changed, Cold, Error) && Cold.Instances.empty(), "An entrance must fit its facade before emission");
        for (int Case=0; Case<6; ++Case)
        {
            auto Bad=Input;
            if (Case==0) Bad.SupportSpan=1.;
            if (Case==1) Bad.Height=std::numeric_limits<double>::quiet_NaN();
            if (Case==2) Bad.Kit.MaximumInstances=2;
            if (Case==3) Bad.Width=-1;
            if (Case==4) Bad.Kit.WindowEvery=0;
            if (Case==5) Bad.Kit.WallThickness=Input.Depth;
            Cold=Plan;
            Require(!Build(Bad, Cold, Error) && Cold.Instances.empty() && Cold.Facades.empty() && !Error.empty(),
                    "Unsupported input must refuse without a partial plan");
        }
        std::cout << "PASS captured layout, deterministic replay, four part families, bounds, kit change, six refusal cases\n";
    }
    catch (const std::exception& E) { std::cerr << E.what() << '\n'; return 1; }
}
