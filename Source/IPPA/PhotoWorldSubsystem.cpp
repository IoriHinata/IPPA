#include "PhotoWorldSubsystem.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

void UPhotoWorldSubsystem::UploadImageFromPath(const FString& ImagePath)
{
    TArray<uint8> ImageBytes;
    if (!FFileHelper::LoadFileToArray(ImageBytes, *ImagePath) || ImageBytes.Num() == 0)
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Не удалось прочитать изображение."));
        return;
    }

    const FString Boundary = TEXT("----IPPAFormBoundary") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Filename = FPaths::GetCleanFilename(ImagePath);
    const FString Header = FString::Printf(
        TEXT("--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"%s\"\r\nContent-Type: image/jpeg\r\n\r\n"),
        *Boundary, *Filename);
    const FString Footer = FString::Printf(TEXT("\r\n--%s--\r\n"), *Boundary);

    TArray<uint8> Body;
    FTCHARToUTF8 HeaderUtf8(*Header);
    Body.Append(reinterpret_cast<const uint8*>(HeaderUtf8.Get()), HeaderUtf8.Length());
    Body.Append(ImageBytes);
    FTCHARToUTF8 FooterUtf8(*Footer);
    Body.Append(reinterpret_cast<const uint8*>(FooterUtf8.Get()), FooterUtf8.Length());

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(FPaths::Combine(ServerUrl, TEXT("api/v1/jobs")));
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Content-Type"), TEXT("multipart/form-data; boundary=") + Boundary);
    Request->SetContent(Body);
    Request->OnProcessRequestComplete().BindUObject(this, &UPhotoWorldSubsystem::HandleUploadResponse);
    if (!Request->ProcessRequest())
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Не удалось отправить запрос на сервер."));
    }
}

void UPhotoWorldSubsystem::CheckJob(const FString& JobId)
{
    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(FPaths::Combine(ServerUrl, TEXT("api/v1/jobs/") + JobId));
    Request->SetVerb(TEXT("GET"));
    Request->OnProcessRequestComplete().BindLambda(
        [this, JobId](FHttpRequestPtr Req, FHttpResponsePtr Res, bool bOk)
        {
            HandleJobResponse(JobId, Req, Res, bOk);
        });
    Request->ProcessRequest();
}

void UPhotoWorldSubsystem::HandleUploadResponse(FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful)
{
    if (!bWasSuccessful || !Response.IsValid() || !EHttpResponseCodes::IsOk(Response->GetResponseCode()))
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Сервер реконструкции недоступен или вернул ошибку."));
        return;
    }
    TSharedPtr<FJsonObject> Json;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
    if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Некорректный ответ сервера."));
        return;
    }
    FString JobId;
    Json->TryGetStringField(TEXT("job_id"), JobId);
    OnJobUpdated.Broadcast(JobId, TEXT("queued"), TEXT(""), TEXT("Фотография принята в обработку."));
}

void UPhotoWorldSubsystem::HandleJobResponse(FString JobId, FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful)
{
    if (!bWasSuccessful || !Response.IsValid())
    {
        OnJobUpdated.Broadcast(JobId, TEXT("error"), TEXT(""), TEXT("Не удалось получить состояние задачи."));
        return;
    }
    TSharedPtr<FJsonObject> Json;
    const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
    if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
    {
        OnJobUpdated.Broadcast(JobId, TEXT("error"), TEXT(""), TEXT("Некорректный ответ сервера."));
        return;
    }
    FString Status, SceneUrl, Message;
    Json->TryGetStringField(TEXT("status"), Status);
    Json->TryGetStringField(TEXT("scene_url"), SceneUrl);
    Json->TryGetStringField(TEXT("message"), Message);
    OnJobUpdated.Broadcast(JobId, Status, SceneUrl, Message);
}
