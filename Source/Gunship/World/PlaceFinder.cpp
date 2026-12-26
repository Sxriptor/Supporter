#include "World/PlaceFinder.h"

#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Gunship.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Internationalization/Regex.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PlaceFinderLocal
{
	/** Asked one after the other until one has time. */
	static const TCHAR* const MapServers[] = {TEXT("https://overpass-api.de/api/interpreter"), TEXT("https://overpass.private.coffee/api/interpreter"),
		TEXT("https://overpass.kumi.systems/api/interpreter"), TEXT("https://overpass-api.de/api/interpreter")};
	static constexpr int32 MostPacked = 12 * 1024 * 1024;
	static constexpr int32 MostUnpacked = 60 * 1024 * 1024;

	static FString MyFolder()
	{
		return FString(FPlatformProcess::UserSettingsDir()) / TEXT("Gunship/Places");
	}
	/** What hosts sent. Gone when the game ends. */
	static FString GivenFolder()
	{
		return FString(FPlatformProcess::UserTempDir()) / TEXT("GunshipPlaces");
	}
	static FString FileIn(const FString& Folder, FName Id)
	{
		return Folder / (Id.ToString().ToLower() + TEXT(".json"));
	}
}

bool PlaceFiles::IsMine(FName Id)
{
	// The id may come from a host and becomes a file name: nothing but this form
	const FString Text = Id.ToString().ToLower();
	bool bGood = Text.Len() == 11 && Text.StartsWith(TEXT("my_"));
	for (int32 Index = 3; bGood && Index < Text.Len(); ++Index)
	{
		bGood = FChar::IsHexDigit(Text[Index]);
	}
	return bGood;
}

FString PlaceFiles::GetFile(FName Id)
{
	using namespace PlaceFinderLocal;
	if (!IsMine(Id))
	{
		return FPaths::ProjectContentDir() / TEXT("Places") / (FPaths::MakeValidFileName(Id.ToString()) + TEXT(".json"));
	}
	const FString FromHost = FileIn(GivenFolder(), Id);
	return IFileManager::Get().FileExists(*FromHost) ? FromHost : FileIn(MyFolder(), Id);
}

TArray<FName> PlaceFiles::GetMine()
{
	const FString Folder = PlaceFinderLocal::MyFolder();
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder / TEXT("my_*.json")), true, false);
	Files.Sort([&Folder](const FString& A, const FString& B) { return IFileManager::Get().GetTimeStamp(*(Folder / A)) > IFileManager::Get().GetTimeStamp(*(Folder / B)); });
	TArray<FName> Out;
	for (const FString& File : Files)
	{
		const FName Id(*FPaths::GetBaseFilename(File));
		if (IsMine(Id))
		{
			Out.Add(Id);
		}
	}
	return Out;
}

void PlaceFiles::DeleteMine()
{
	for (const FName Id : GetMine())
	{
		IFileManager::Get().Delete(*PlaceFinderLocal::FileIn(PlaceFinderLocal::MyFolder(), Id));
	}
}

bool PlaceFiles::GetTitle(FName Id, FString& OutName, FString& OutBiome)
{
	const TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*GetFile(Id), FILEREAD_Silent));
	if (!Reader)
	{
		return false;
	}
	TArray<uint8> Head;
	Head.SetNumZeroed(static_cast<int32>(FMath::Min<int64>(Reader->TotalSize(), 600)));
	Reader->Serialize(Head.GetData(), Head.Num());
	const FString Text(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Head.GetData()), Head.Num()));
	FRegexMatcher Match(FRegexPattern(TEXT("\"name\"\\s*:\\s*\"([^\"]*)\"[\\s\\S]*?\"biome\"\\s*:\\s*\"([^\"]*)\"")), Text);
	if (!Match.FindNext())
	{
		return false;
	}
	OutName = Match.GetCaptureGroup(1);
	OutBiome = Match.GetCaptureGroup(2);
	return true;
}

FString PlaceFiles::GetOperation(FName Id)
{
	static const TCHAR* const First[] = {TEXT("SILVER"), TEXT("BROKEN"), TEXT("QUIET"), TEXT("COPPER"), TEXT("LONG"), TEXT("PAPER"), TEXT("BITTER"), TEXT("HOLLOW"),
		TEXT("CROOKED"), TEXT("SLEEPLESS"), TEXT("RUSTY"), TEXT("BORROWED"), TEXT("EMPTY"), TEXT("STUBBORN"), TEXT("NORTHERN"), TEXT("LAST")};
	static const TCHAR* const Second[] = {TEXT("LANTERN"), TEXT("MAILBOX"), TEXT("DRIVEWAY"), TEXT("ORCHARD"), TEXT("SPARROW"), TEXT("CHIMNEY"), TEXT("HARVEST"), TEXT("PORCH"),
		TEXT("KETTLE"), TEXT("RIVER"), TEXT("ANVIL"), TEXT("FENCE"), TEXT("BADGER"), TEXT("CURFEW"), TEXT("WINDMILL"), TEXT("SUNDAY")};
	const uint32 Hash = FCrc::StrCrc32(*Id.ToString().ToLower());
	return FString::Printf(TEXT("OPERATION %s %s"), First[Hash % UE_ARRAY_COUNT(First)], Second[(Hash / 97) % UE_ARRAY_COUNT(Second)]);
}

// ---- Address in, town out

UPlaceFinder* UPlaceFinder::Get(const UObject* Context)
{
	const UWorld* World = IsValid(Context) ? Context->GetWorld() : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	return Game ? Game->GetSubsystem<UPlaceFinder>() : nullptr;
}

void UPlaceFinder::Deinitialize()
{
	Cancel();
	if (!Given.IsNone())
	{
		IFileManager::Get().Delete(*PlaceFinderLocal::FileIn(PlaceFinderLocal::GivenFolder(), Given));
	}
	Super::Deinitialize();
}

float UPlaceFinder::GetPart() const
{
	return Wanted.IsEmpty() ? Steps * 0.15f : 0.3f + 0.4f * Order.Tiles.Num() / Wanted.Num() + (Steps > 2 ? 0.2f : 0.f);
}

void UPlaceFinder::Cancel()
{
	++Turn;
	bBusy = false;
	Status.Reset();
	for (const FHttpRequestPtr& Request : Requests)
	{
		if (Request.IsValid())
		{
			Request->OnProcessRequestComplete().Unbind();
			Request->CancelRequest();
		}
	}
	Requests.Reset();
}

void UPlaceFinder::Fail(const FString& Why)
{
	UE_LOG(LogGunship, Warning, TEXT("Address: %s"), *Why);
	Cancel();
	Status = Why;
}

void UPlaceFinder::Ask(const FString& Url, const FString& Form, float Timeout, TFunction<void(FHttpResponsePtr)> Then)
{
	const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url);
	// Instead of the usual one, which has the name of the PC's system in it
	Request->SetHeader(TEXT("User-Agent"), TEXT("LowPolyMapGame/1.0"));
	Request->SetHeader(TEXT("Accept-Language"), TEXT("en"));
	Request->SetTimeout(Timeout);
	if (Form.IsEmpty())
	{
		Request->SetVerb(TEXT("GET"));
	}
	else
	{
		Request->SetVerb(TEXT("POST"));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/x-www-form-urlencoded"));
		Request->SetContentAsString(Form);
	}
	Request->OnProcessRequestComplete().BindWeakLambda(this, [this, Mine = Turn, Then = MoveTemp(Then)](FHttpRequestPtr Done, FHttpResponsePtr Response, bool bOk)
	{
		if (Mine != Turn)
		{
			return;
		}
		// A copy: the answer may end everything, this function too
		const TFunction<void(FHttpResponsePtr)> Next = Then;
		Requests.Remove(Done);
		Next(bOk ? Response : nullptr);
	});
	Requests.Add(Request);
	Request->ProcessRequest();
}

void UPlaceFinder::Find(const FString& Address)
{
	if (bBusy)
	{
		return;
	}
	Cancel();
	const FString Clean = Address.TrimStartAndEnd();
	if (Clean.Len() < 3)
	{
		Status = TEXT("TYPE AN ADDRESS FIRST");
		return;
	}
	bBusy = true;
	Steps = 0;
	Server = 0;
	Order = FPlaceOrder();
	Wanted.Reset();
	Status = TEXT("LOOKING FOR THE ADDRESS");
	Ask(TEXT("https://nominatim.openstreetmap.org/search?format=jsonv2&limit=1&addressdetails=1&q=") + FGenericPlatformHttp::UrlEncode(Clean), FString(), 25.f, [this](FHttpResponsePtr Response)
	{
		if (!Response)
		{
			Fail(TEXT("NO ANSWER. IS THIS PC ONLINE?"));
		}
		else if (Response->GetResponseCode() != 200)
		{
			UE_LOG(LogGunship, Warning, TEXT("Address search: HTTP %d"), Response->GetResponseCode());
			Fail(TEXT("THE ADDRESS SEARCH IS BUSY. TRY AGAIN IN A MINUTE"));
		}
		else
		{
			ReadAddress(Response->GetContentAsString());
		}
	});
}

void UPlaceFinder::ReadAddress(const FString& Text)
{
	TArray<TSharedPtr<FJsonValue>> List;
	const TSharedPtr<FJsonObject>* Found = nullptr;
	FString Lat, Lon;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), List) || List.IsEmpty() || !List[0].IsValid() || !List[0]->TryGetObject(Found)
		|| !(*Found)->TryGetStringField(TEXT("lat"), Lat) || !(*Found)->TryGetStringField(TEXT("lon"), Lon))
	{
		Fail(TEXT("NOBODY KNOWS THAT ADDRESS. TRY STREET, TOWN, COUNTRY"));
		return;
	}
	Order.Lat = FCString::Atod(*Lat);
	Order.Lon = FCString::Atod(*Lon);
	if (FMath::Abs(Order.Lat) > 80.0 || FMath::Abs(Order.Lon) > 179.8)
	{
		Fail(TEXT("TOO CLOSE TO THE END OF THE MAP"));
		return;
	}
	FString Town, Land;
	const TSharedPtr<FJsonObject>* Parts = nullptr;
	if ((*Found)->TryGetObjectField(TEXT("address"), Parts))
	{
		for (const TCHAR* Key : {TEXT("city"), TEXT("town"), TEXT("village"), TEXT("hamlet"), TEXT("municipality"), TEXT("suburb"), TEXT("county")})
		{
			if (Town.IsEmpty())
			{
				(*Parts)->TryGetStringField(Key, Town);
			}
		}
		FString Code;
		(*Parts)->TryGetStringField(TEXT("country"), Land);
		(*Parts)->TryGetStringField(TEXT("country_code"), Code);
		if (Code == TEXT("us") || Code == TEXT("ca") || Code == TEXT("au"))
		{
			(*Parts)->TryGetStringField(TEXT("state"), Land);
		}
	}
	Order.Name = Town.IsEmpty() ? FString(TEXT("Your town")) : Land.IsEmpty() ? Town : Town + TEXT(", ") + Land;
	Steps = 1;
	UE_LOG(LogGunship, Log, TEXT("Address found in %s"), *Order.Name);
	AskMap();
}

void UPlaceFinder::AskMap()
{
	using namespace PlaceFinderLocal;
	Status = Server == 0 ? TEXT("GETTING STREETS AND HOUSES") : TEXT("GETTING STREETS AND HOUSES FROM ANOTHER SERVER");
	const FString Form = TEXT("data=") + FGenericPlatformHttp::UrlEncode(PlaceMaker::GetQuery(Order.Lat, Order.Lon));
	Ask(MapServers[Server], Form, 100.f, [this](FHttpResponsePtr Response)
	{
		// A busy server may also say 200 and put the bad news into "remark"
		const bool bGood = Response && Response->GetResponseCode() == 200;
		FString Text = bGood ? Response->GetContentAsString() : FString();
		if (!bGood || Text.Right(600).Contains(TEXT("\"remark\"")))
		{
			UE_LOG(LogGunship, Warning, TEXT("Map server %d: HTTP %d"), Server, Response ? Response->GetResponseCode() : 0);
			if (++Server < UE_ARRAY_COUNT(MapServers))
			{
				AskMap();
				return;
			}
			Fail(TEXT("THE MAP SERVERS ARE BUSY. TRY AGAIN IN A FEW MINUTES"));
			return;
		}
		Order.Map = MoveTemp(Text);
		Steps = 2;
		Asked = 0;
		Wanted = PlaceMaker::GetTiles(Order.Lat, Order.Lon);
		Status = TEXT("GETTING HILLS AND VALLEYS");
		AskTiles();
	});
}

void UPlaceFinder::AskTiles()
{
	while (Asked < Wanted.Num() && Asked - Order.Tiles.Num() < 6)
	{
		const FIntVector Tile = Wanted[Asked++];
		Ask(FString::Printf(TEXT("https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%d/%d/%d.png"), Tile.X, Tile.Y, Tile.Z), FString(), 40.f, [this, Tile](FHttpResponsePtr Response)
		{
			// A town without its hills is still a town: a missing tile is flat
			Order.Tiles.Add(Tile, Response && Response->GetResponseCode() == 200 ? Response->GetContent() : TArray<uint8>());
			if (Order.Tiles.Num() == Wanted.Num())
			{
				Build();
			}
			else
			{
				AskTiles();
			}
		});
	}
}

void UPlaceFinder::Build()
{
	Steps = 3;
	Status = TEXT("BUILDING THE TOWN");
	const FName Id(*FString::Printf(TEXT("my_%08x"), HashCombineFast(GetTypeHash(FMath::RoundToInt32(Order.Lat * 20000.0)), GetTypeHash(FMath::RoundToInt32(Order.Lon * 20000.0)))));
	Async(EAsyncExecution::Thread, [Weak = TWeakObjectPtr<UPlaceFinder>(this), Mine = Turn, Id, Work = MoveTemp(Order)]()
	{
		const double Start = FPlatformTime::Seconds();
		FPlaceAnswer Answer = PlaceMaker::Make(Work);
		const FString File = PlaceFinderLocal::FileIn(PlaceFinderLocal::MyFolder(), Id);
		if (Answer.Problem.IsEmpty() && !FFileHelper::SaveStringToFile(Answer.Json, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			Answer.Problem = TEXT("COULD NOT SAVE THE TOWN ON THIS PC");
		}
		const double Seconds = FPlatformTime::Seconds() - Start;
		AsyncTask(ENamedThreads::GameThread, [Weak, Mine, Id, Seconds, Answer = MoveTemp(Answer)]()
		{
			UPlaceFinder* Finder = Weak.Get();
			if (!Finder || Mine != Finder->Turn)
			{
				return;
			}
			if (!Answer.Problem.IsEmpty())
			{
				Finder->Fail(Answer.Problem);
				return;
			}
			UE_LOG(LogGunship, Log, TEXT("Town %s: %s, %d houses (%d made up), %d roads, %d trees, %d KB, built in %.1f s"), *Id.ToString(), *Answer.Biome, Answer.Houses,
				Answer.Invented, Answer.Roads, Answer.Trees, Answer.Json.Len() / 1024, Seconds);
			Finder->Cancel();
			Finder->PackedId = NAME_None;
			Finder->OnFound.Broadcast(Id);
		});
	});
	Order = FPlaceOrder();
}

// ---- Online

const TArray<uint8>& UPlaceFinder::GetPacked(FName Id)
{
	if (PackedId != Id)
	{
		PackedId = Id;
		Packed.Reset();
		TArray<uint8> Plain;
		if (PlaceFiles::IsMine(Id) && FFileHelper::LoadFileToArray(Plain, *PlaceFiles::GetFile(Id)))
		{
			int32 Size = FCompression::CompressMemoryBound(NAME_Zlib, Plain.Num());
			Packed.SetNumUninitialized(Size + 4);
			if (FCompression::CompressMemory(NAME_Zlib, Packed.GetData() + 4, Size, Plain.GetData(), Plain.Num()))
			{
				const int32 Whole = Plain.Num();
				FMemory::Memcpy(Packed.GetData(), &Whole, 4);
				Packed.SetNum(Size + 4);
			}
			else
			{
				Packed.Reset();
			}
		}
	}
	return Packed;
}

void UPlaceFinder::TakePart(FName Id, int32 Index, int32 Total, const TArray<uint8>& Bytes)
{
	using namespace PlaceFinderLocal;
	if (!PlaceFiles::IsMine(Id) || Total < 5 || Total > MostPacked || Given == Id)
	{
		return;
	}
	if (Incoming != Id || IncomingTotal != Total)
	{
		Incoming = Id;
		IncomingTotal = Total;
		GotParts = 0;
		PackedId = NAME_None;
		Packed.Reset(Total);
	}
	if (Index != GotParts || Bytes.IsEmpty() || Packed.Num() + Bytes.Num() > Total)
	{
		return;
	}
	Packed.Append(Bytes);
	++GotParts;
	if (Packed.Num() < Total)
	{
		return;
	}
	int32 Whole = 0;
	FMemory::Memcpy(&Whole, Packed.GetData(), 4);
	TArray<uint8> Plain;
	if (Whole > 0 && Whole <= MostUnpacked)
	{
		Plain.SetNumUninitialized(Whole);
		if (FCompression::UncompressMemory(NAME_Zlib, Plain.GetData(), Whole, Packed.GetData() + 4, Packed.Num() - 4))
		{
			FFileHelper::SaveArrayToFile(Plain, *FileIn(GivenFolder(), Id));
		}
	}
	UE_LOG(LogGunship, Log, TEXT("The host's town is here: %d KB, %d KB unpacked"), Total / 1024, Whole / 1024);
	Packed.Reset();
	Incoming = NAME_None;
	// Also if it is broken: then there is another place, but no endless waiting
	Given = Id;
}
