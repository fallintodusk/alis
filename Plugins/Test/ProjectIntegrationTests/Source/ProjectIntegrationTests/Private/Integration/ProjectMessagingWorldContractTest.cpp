#include "Contracts/ProjectMessagingSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "ProjectBuildingCellSubsystem.h"
#include "ProjectWorldCellSubsystem.h"

namespace
{
    const FName FixtureCell(TEXT("FixtureSharedCell"));

    struct FMessageTestWorld
    {
        explicit FMessageTestWorld(FName WorldName)
        {
            World = UWorld::CreateWorld(EWorldType::Game, false, WorldName);
            FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
            Context.SetCurrentWorld(World);
            World->InitializeActorsForPlay(FURL());
            Messaging = World->GetSubsystem<UProjectMessagingSubsystem>();
            Source = World->GetSubsystem<UProjectWorldCellSubsystem>();
            Assembly = World->GetSubsystem<UProjectBuildingCellSubsystem>();
        }

        ~FMessageTestWorld() { Destroy(); }

        void Destroy()
        {
            if (World)
            {
                World->DestroyWorld(false);
                GEngine->DestroyWorldContext(World);
                World = nullptr;
            }
        }

        bool IsReady() const { return Messaging && Source && Assembly; }
        void Tick() const { if (World) World->Tick(LEVELTICK_All, 0.016f); }

        UWorld* World = nullptr;
        UProjectMessagingSubsystem* Messaging = nullptr;
        UProjectWorldCellSubsystem* Source = nullptr;
        UProjectBuildingCellSubsystem* Assembly = nullptr;
    };

    class FMessageWorldScenario final : public IAutomationLatentCommand
    {
    public:
        explicit FMessageWorldScenario(FAutomationTestBase& InTest)
            : Test(InTest), A(TEXT("ProjectMessagingFixtureA")), B(TEXT("ProjectMessagingFixtureB")) {}

        bool Start()
        {
            if (!Test.TestTrue(TEXT("Production subsystems start in both worlds"), A.IsReady() && B.IsReady()))
            {
                return false;
            }
            A.Assembly->Tick(0.25f);
            B.Assembly->Tick(0.25f);
            A.Messaging->Subscribe(Topic, FProjectWorldCellNotice::StaticStruct(),
                [this](const FProjectWorldMessage& Notice) { ++NoticesA; LastNoticeRevisionA = Notice.Revision; });
            B.Messaging->Subscribe(Topic, FProjectWorldCellNotice::StaticStruct(),
                [this](const FProjectWorldMessage&) { ++NoticesB; });
            Commit(A, true);
            Commit(A, true);
            FProjectWorldMessage Stale;
            Stale.Topic = Topic;
            Stale.Subject = FixtureCell;
            Stale.Revision = 1;
            Stale.Payload = FInstancedStruct::Make(FProjectWorldCellNotice{});
            A.Messaging->Publish(Stale);
            QueueMixedPayloads();
            Test.TestEqual(TEXT("Publishing does not invoke consumers inline"), NoticesA, 0);
            return true;
        }

        bool Update() override
        {
            // Native tick functions execute at most once per engine frame.
            if (LastTick == GFrameCounter)
            {
                return false;
            }
            LastTick = GFrameCounter;
            const int32 BeforeTick = BurstDeliveries;
            A.Tick();
            B.Tick();
            PeakBurstPerTick = FMath::Max(PeakBurstPerTick, BurstDeliveries - BeforeTick);

            switch (Frame++)
            {
            case 1:
                CheckInitialDelivery();
                Commit(B, true);
                break;
            case 3:
                CheckIsolationAndTeardown();
                Commit(B, false);
                break;
            case 5:
                Test.TestEqual(TEXT("Surviving world delivered its retirement"), NoticesB, 2);
                Test.TestFalse(TEXT("Assembly removed the retired cell"), B.Assembly->GetCells().AvailableCells.Contains(FixtureCell));
                QueueBurst();
                break;
            case 11:
                Test.TestTrue(TEXT("Burst delivery respects the per-tick budget"), PeakBurstPerTick <= 128);
                Test.TestEqual(TEXT("Accepted burst notices are delivered"), BurstDeliveries, 512);
                Test.TestEqual(TEXT("Unsubscribe during delivery is immediate"), SelfDeliveries, 1);
                CheckRecovery();
                Test.AddInfo(FString::Printf(TEXT("World notices A=%d B=%d, burst deliveries=%d, peak per tick=%d, self-unsubscribe deliveries=%d"),
                    NoticesA, NoticesB, BurstDeliveries, PeakBurstPerTick, SelfDeliveries));
                return true;
            }
            return false;
        }

    private:
        void Commit(FMessageTestWorld& Fixture, bool bAvailable)
        {
            Test.TestTrue(TEXT("World commits and queues a notice"),
                Fixture.Source->CommitCellChange(FixtureCell, bAvailable) == EProjectMessagePublishResult::Queued);
        }

        void CheckInitialDelivery()
        {
            Test.TestEqual(TEXT("First payload type on the shared topic and subject is delivered once"), CellPayloadDeliveries, 1);
            Test.TestEqual(TEXT("Second payload type on the shared topic and subject is delivered once"), VectorPayloadDeliveries, 1);
            Test.TestEqual(TEXT("Two revisions coalesced to one notice"), NoticesA, 1);
            Test.TestEqual(TEXT("An out-of-order notice cannot replace the newest pending revision"), LastNoticeRevisionA, int64(2));
            Test.TestEqual(TEXT("Assembly applied the revision before its recovery interval"),
                A.Assembly->GetCells().AvailableCells.FindRef(FixtureCell), int64(2));
            Test.TestEqual(TEXT("Same cell ID in a second world stays isolated"), NoticesB, 0);
            Test.TestFalse(TEXT("Second Assembly has no first-world cells"), B.Assembly->GetCells().AvailableCells.Contains(FixtureCell));

            FProjectWorldMessage Unobserved;
            Unobserved.Topic = TEXT("Fixture.Unobserved");
            Unobserved.Subject = FixtureCell;
            Unobserved.Revision = 1;
            Unobserved.Payload = FInstancedStruct::Make(FProjectWorldCellNotice{});
            Test.TestTrue(TEXT("An available provider distinguishes zero subscribers"),
                A.Messaging->Publish(Unobserved) == EProjectMessagePublishResult::NoSubscribers);
            Unobserved.Topic = TEXT("Project.World.Cell.Changed.Child");
            Test.TestTrue(TEXT("A child topic does not match the cell listener"),
                A.Messaging->Publish(Unobserved) == EProjectMessagePublishResult::NoSubscribers);
            Unobserved.Topic = Topic;
            Unobserved.Payload = FInstancedStruct::Make(FVector::OneVector);
            Test.TestTrue(TEXT("A different reflected type cannot reach the cell listener"),
                A.Messaging->Publish(Unobserved) == EProjectMessagePublishResult::NoSubscribers);

            const auto Handle = A.Messaging->Subscribe(Topic, FProjectWorldCellNotice::StaticStruct(),
                [this](const FProjectWorldMessage&) { ++LateDeliveries; });
            FProjectWorldCellSnapshot LateSnapshot;
            Test.TestTrue(TEXT("A late consumer can read committed state"), A.Source->ReadIfChanged(0, LateSnapshot));
            Test.TestEqual(TEXT("The late snapshot retains the latest revision"),
                LateSnapshot.AvailableCells.FindRef(FixtureCell), int64(2));
            Commit(A, true);
            A.Messaging->Unsubscribe(Topic, Handle);
        }

        void QueueMixedPayloads()
        {
            FProjectWorldMessage Message;
            Message.Topic = TEXT("Fixture.SharedPayloadTopic");
            Message.Subject = FixtureCell;
            Message.Revision = 1;
            Message.Payload = FInstancedStruct::Make(FProjectWorldCellNotice{});
            A.Messaging->Subscribe(Message.Topic, Message.Payload.GetScriptStruct(), [this](const FProjectWorldMessage& Notice)
            {
                ++CellPayloadDeliveries;
                Test.TestEqual(TEXT("Cell payload retains its revision"), Notice.Revision, int64(1));
            });
            Test.TestTrue(TEXT("The first payload is queued"),
                A.Messaging->Publish(Message) == EProjectMessagePublishResult::Queued);

            Message.Revision = 2;
            Message.Payload = FInstancedStruct::Make(FVector::OneVector);
            A.Messaging->Subscribe(Message.Topic, Message.Payload.GetScriptStruct(), [this](const FProjectWorldMessage& Notice)
            {
                ++VectorPayloadDeliveries;
                Test.TestEqual(TEXT("Vector payload retains its revision"), Notice.Revision, int64(2));
            });
            Test.TestTrue(TEXT("The second payload is queued"),
                A.Messaging->Publish(Message) == EProjectMessagePublishResult::Queued);
        }

        void CheckIsolationAndTeardown()
        {
            Test.TestEqual(TEXT("Second Assembly observes its own first revision"),
                B.Assembly->GetCells().AvailableCells.FindRef(FixtureCell), int64(1));
            Test.TestEqual(TEXT("Unsubscribed listener received neither history nor the queued update"), LateDeliveries, 0);
            Test.TestEqual(TEXT("First subscriber received its two deliveries only"), NoticesA, 2);
            Commit(A, true);
            A.Destroy();
            Test.TestEqual(TEXT("Teardown drops the pending notice"), NoticesA, 2);
        }

        void QueueBurst()
        {
            FProjectWorldMessage Message;
            Message.Topic = TEXT("Fixture.Burst");
            Message.Revision = 1;
            Message.Payload = FInstancedStruct::Make(FVector::OneVector);
            B.Messaging->Subscribe(Message.Topic, Message.Payload.GetScriptStruct(),
                [this](const FProjectWorldMessage&) { ++BurstDeliveries; });
            SelfSubscription = B.Messaging->Subscribe(Message.Topic, Message.Payload.GetScriptStruct(),
                [this](const FProjectWorldMessage& Notice)
                {
                    ++SelfDeliveries;
                    B.Messaging->Unsubscribe(Notice.Topic, SelfSubscription);
                });
            int32 Queued = 0;
            for (int32 Index = 0; Index < 512; ++Index)
            {
                Message.Subject = FName(*FString::Printf(TEXT("BurstCell%d"), Index));
                Queued += B.Messaging->Publish(Message) == EProjectMessagePublishResult::Queued ? 1 : 0;
            }
            Test.TestEqual(TEXT("The bounded pending queue accepted its capacity"), Queued, 512);
            Message.Subject = TEXT("OverflowCell");
            Test.TestTrue(TEXT("Exceeding the pending cap signals backpressure"),
                B.Messaging->Publish(Message) == EProjectMessagePublishResult::Backpressured);
        }

        void CheckRecovery()
        {
            UClass* AsyncProvider = FindObject<UClass>(nullptr,
                TEXT("/Script/ProjectMessagingAsync.ProjectAsyncMessagingSubsystem"));
            auto* Transport = AsyncProvider ? B.World->GetSubsystemBase(AsyncProvider) : nullptr;
            if (!Test.TestNotNull(TEXT("Enabled transport for the recovery control"), Transport))
            {
                return;
            }
            B.Messaging->UnregisterTransport(*Transport);
            Test.TestTrue(TEXT("World commits its final revision when delivery is unavailable"),
                B.Source->CommitCellChange(FixtureCell, true) == EProjectMessagePublishResult::Unavailable);
            Test.TestFalse(TEXT("Assembly has not received the unavailable notice"),
                B.Assembly->GetCells().AvailableCells.Contains(FixtureCell));
            B.Assembly->Tick(0.25f);
            Test.TestEqual(TEXT("Assembly recovers the missing final notice from the owner"),
                B.Assembly->GetCells().AvailableCells.FindRef(FixtureCell), int64(3));
        }

        FAutomationTestBase& Test;
        FMessageTestWorld A;
        FMessageTestWorld B;
        const FName Topic = FProjectWorldCellNotice::Topic();
        uint64 LastTick = GFrameCounter;
        int64 LastNoticeRevisionA = 0;
        int32 Frame = 0;
        int32 NoticesA = 0;
        int32 NoticesB = 0;
        int32 CellPayloadDeliveries = 0;
        int32 VectorPayloadDeliveries = 0;
        int32 LateDeliveries = 0;
        int32 BurstDeliveries = 0;
        int32 SelfDeliveries = 0;
        int32 PeakBurstPerTick = 0;
        FDelegateHandle SelfSubscription;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectMessagingWorldContractTest, "Project.Messaging.World.Contract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectMessagingWorldContractTest::RunTest(const FString&)
{
    auto Scenario = MakeShared<FMessageWorldScenario>(*this);
    if (!Scenario->Start())
    {
        return false;
    }
    FAutomationTestFramework::Get().EnqueueLatentCommand(Scenario);
    return true;
}
