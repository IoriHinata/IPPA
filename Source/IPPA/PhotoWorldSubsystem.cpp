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

namespace
{
    FString GetImageMimeType(const FString& ImagePath)
    {
        const FString Extension = FPaths::GetExtension(ImagePath).ToLower();
        if (Extension == TEXT("png")) return TEXT("image/png");
        if (Extension == TEXT("webp")) return TEXT("image/webp");
        if (Extension == TEXT("jpg") || Extension == TEXT("jpeg")) return TEXT("image/jpeg");
        return FString();
    }

    FString BuildApiUrl(const FString& BaseUrl, const FString& Endpoint)
    {
        return BaseUrl.TrimEndChars(TEXT("/")) + TEXT("/") + Endpoint;
    }
}

void UPhotoWorldSubsystem::UploadImageFromPath(const FString& ImagePath)
{
    const FString MimeType = GetImageMimeType(ImagePath);
    if (MimeType.IsEmpty())
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Поддерживаются только JPG, PNG и WebP."));
        return;
    }

    TArray<uint8> ImageBytes;
    if (!FFileHelper::LoadFileToArray(ImageBytes, *ImagePath) || ImageBytes.Num() == 0)
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Не удалось прочитать изображение."));
        return;
    }

    const FString Boundary = TEXT("----IPPAFormBoundary") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FString Filename = FPaths::GetCleanFilename(ImagePath);
    Filename.ReplaceInline(TEXT("\""), TEXT(""));
    Filename.ReplaceInline(TEXT("\r"), TEXT(""));
    Filename.ReplaceInline(TEXT("\n"), TEXT(""));
    const FString Header = FString::Printf(
        TEXT("--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n"),
        *Boundary, *Filename, *MimeType);
    const FString Footer = FString::Printf(TEXT("\r\n--%s--\r\n"), *Boundary);

    TArray<uint8> Body;
    FTCHARToUTF8 HeaderUtf8(*Header);
    Body.Append(reinterpret_cast<const uint8*>(HeaderUtf8.Get()), HeaderUtf8.Length());
    Body.Append(ImageBytes);
    FTCHARToUTF8 FooterUtf8(*Footer);
    Body.Append(reinterpret_cast<const uint8*>(FooterUtf8.Get()), FooterUtf8.Length());

    TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(BuildApiUrl(ServerUrl, TEXT("api/v1/jobs")));
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Content-Type"), TEXT("multipart/form-data; boundary=") + Boundary);
    Request->SetTimeout(120.0f);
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
    Request->SetURL(BuildApiUrl(ServerUrl, TEXT("api/v1/jobs/") + JobId));
    Request->SetVerb(TEXT("GET"));
    Request->SetTimeout(30.0f);
    Request->OnProcessRequestComplete().BindLambda(
        [this, JobId](FHttpRequestPtr Req, FHttpResponsePtr Res, bool bOk)
        {
            HandleJobResponse(JobId, Req, Res, bOk);
        });
    if (!Request->ProcessRequest())
    {
        OnJobUpdated.Broadcast(JobId, TEXT("error"), TEXT(""), TEXT("Не удалось начать проверку состояния задачи."));
    }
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
    if (JobId.IsEmpty())
    {
        OnJobUpdated.Broadcast(TEXT(""), TEXT("error"), TEXT(""), TEXT("Сервер не вернул идентификатор задачи."));
        return;
    }
    OnJobUpdated.Broadcast(JobId, TEXT("queued"), TEXT(""), TEXT("Фотография принята в обработку."));
}

void UPhotoWorldSubsystem::HandleJobResponse(FString JobId, FHttpRequestPtr Request, FHttpResponsePtr Response, bool bWasSuccessful)
{
    if (!bWasSuccessful || !Response.IsValid() || !EHttpResponseCodes::IsOk(Response->GetResponseCode()))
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
