#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PhotoWorldSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FIPPAJobUpdated,
    const FString&, JobId,
    const FString&, Status,
    const FString&, SceneUrl,
    const FString&, Message);

/**
 * Sends a selected photograph to the IPPA reconstruction service.
 * The AI models run on the server; the phone receives a lightweight GLB scene.
 */
UCLASS()
class IPPA_API UPhotoWorldSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintAssignable, Category = "IPPA|Reconstruction")
    FIPPAJobUpdated OnJobUpdated;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "IPPA|Reconstruction")
    FString ServerUrl = TEXT("http://127.0.0.1:8000");

    UFUNCTION(BlueprintCallable, Category = "IPPA|Reconstruction")
    void UploadImageFromPath(const FString& ImagePath);

    UFUNCTION(BlueprintCallable, Category = "IPPA|Reconstruction")
    void CheckJob(const FString& JobId);

private:
    void HandleUploadResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful);
    void HandleJobResponse(FString JobId, FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful);
};
