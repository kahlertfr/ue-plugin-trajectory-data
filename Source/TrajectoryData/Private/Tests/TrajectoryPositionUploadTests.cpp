#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "TrajectoryBufferProvider.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "HAL/PlatformProcess.h"
#include "HAL/Event.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrajectoryPositionUploadSnapshot,
    "TrajectoryData.Visualization.PositionUploadSnapshot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FTrajectoryPositionUploadSnapshot::RunTest(const FString&)
{
    if (!GIsThreadedRendering) { AddError(TEXT("Run with threaded rendering enabled.")); return false; }
    FTrajectoryPositionBufferResource Resource;
    FEvent* Gate = FPlatformProcess::GetSynchEventFromPool(true);
    ENQUEUE_RENDER_COMMAND(DelayPositionUploads)([Gate](FRHICommandListImmediate&) { Gate->Wait(); });
    bool FirstValid = false, SecondValid = false;
    const auto Verify = [&Resource](const TArray<FVector3f>& Expected, bool& Valid)
    {
        ENQUEUE_RENDER_COMMAND(VerifyPositionUpload)([&Resource, Expected, &Valid](FRHICommandListImmediate& RHICmdList)
        {
            auto SRV = Resource.GetBufferSRV();
            if (!SRV.IsValid()) return;
            auto* Buffer = SRV->GetBuffer();
            const uint32 Bytes = Expected.Num() * sizeof(FVector3f);
            if (!Buffer || Buffer->GetSize() != Bytes) return;
            const void* Data = RHICmdList.LockBuffer(Buffer, 0, Bytes, RLM_ReadOnly);
            Valid = Data && FMemory::Memcmp(Data, Expected.GetData(), Bytes) == 0;
            RHICmdList.UnlockBuffer(Buffer);
        });
    };
    const TArray<FVector3f> First = {FVector3f(1,2,3), FVector3f(4,5,6)};
    Resource.Initialize(First);
    Resource.ReleaseCPUData();
    TestTrue(TEXT("Game-thread position memory can be released before upload"), Resource.GetCPUPositionData().IsEmpty());
    Verify(First, FirstValid);
    TArray<FVector3f> Second = {FVector3f(7,8,9), FVector3f(10,11,12), FVector3f(13,14,15)};
    const auto SecondExpected = Second;
    Resource.Initialize(MoveTemp(Second));
    Resource.ReleaseCPUData();
    Verify(SecondExpected, SecondValid);
    ENQUEUE_RENDER_COMMAND(ReleaseSnapshotTestBuffer)([&Resource](FRHICommandListImmediate&) { Resource.ReleaseResource(); });
    Gate->Trigger();
    FlushRenderingCommands();
    FPlatformProcess::ReturnSynchEventToPool(Gate);
    TestTrue(TEXT("First queued upload retains its original size and values"), FirstValid);
    TestTrue(TEXT("Replacement upload retains its own size and values"), SecondValid);
    return true;
}
#endif
