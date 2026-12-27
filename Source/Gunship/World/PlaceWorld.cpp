#include "World/PlaceWorld.h"

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "Engine/CollisionProfile.h"
#include "Gunship.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Shared/GunshipHub.h"
#include "Shared/LowPoly.h"
#include "World/PlaceFinder.h"
#include "World/PlaceMeshComponent.h"
#include "World/PlaceModels.h"

namespace PlaceWorldLocal
{
	/** The thin ones are silos and chimneys. */
	static bool IsFuelTank(const FPlaceHouse& House)
	{
		return House.Kind == EPlaceHouse::Tank && House.Reach > 900.0;
	}

	/** Road models along one side. */
	static constexpr int32 RoadParts = 3;
	static constexpr int32 MostCraters = 48;
	/** Seconds in one tick for showing pieces while loading. */
	static constexpr double ShowBudget = 0.010;
}

APlaceWorld::APlaceWorld()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

void APlaceWorld::BeginPlay()
{
	Super::BeginPlay();
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->Place = this;
		Hub->OnBlast.AddUObject(this, &APlaceWorld::HandleBlast);
	}
}

void APlaceWorld::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnBlast.RemoveAll(this);
		if (Hub->Place == this)
		{
			Hub->Place = nullptr;
		}
	}
	Super::EndPlay(Reason);
}

float APlaceWorld::GetExtent() const
{
	return Built ? static_cast<float>(Built->Data.Extent) : Super::GetExtent();
}

bool APlaceWorld::WaterSurface(const FVector& At, double& Z) const
{
	return IsReady() && Built && Built->Grid.WaterSurface(Built->Data, FVector2D(At), Z);
}

bool APlaceWorld::WaterUnder(const FVector& At, double& Z) const
{
	return IsReady() && Built && Built->Grid.WaterSurface(Built->Data, FVector2D(At), Z, true);
}

float APlaceWorld::GroundZ(double X, double Y) const
{
	return Built ? static_cast<float>(Built->Data.GroundZ(X, Y)) : 0.f;
}

bool APlaceWorld::IsOpen(const FVector& Where) const
{
	return Built && Built->Grid.IsOpen(FVector2D(Where));
}

bool APlaceWorld::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath, bool bPreferRoads) const
{
	OutPath.Reset();
	TArray<FVector2D> Way;
	if (!Built || !Built->Grid.FindWay(FVector2D(From), FVector2D(To), bPreferRoads, Way))
	{
		return false;
	}
	OutPath.Reserve(Way.Num() + 1);
	OutPath.Add(FVector(From.X, From.Y, GroundZ(From.X, From.Y)));
	for (const FVector2D& Point : Way)
	{
		OutPath.Add(FVector(Point, GroundZ(Point.X, Point.Y)));
	}
	return true;
}

bool APlaceWorld::FindOpenPoint(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutPoint) const
{
	FVector2D Found;
	if (!Built || !Built->Grid.FindPoint(FVector2D(Near), MinDistance, MaxDistance, false, Random, Found))
	{
		return false;
	}
	OutPoint = FVector(Found, GroundZ(Found.X, Found.Y));
	return true;
}

FString APlaceWorld::GetStreet(const FVector& Near) const
{
	FString Found;
	double Best = FMath::Square(9000.0);
	if (Built)
	{
		for (const FPlaceStreet& Street : Built->Data.Streets)
		{
			const double Squared = FVector2D::DistSquared(Street.At, FVector2D(Near));
			if (Squared < Best)
			{
				Best = Squared;
				Found = Street.Name;
			}
		}
	}
	return Found;
}

bool APlaceWorld::FindDoor(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutInside, FVector& OutDoor) const
{
	if (!Built || Built->Data.Houses.IsEmpty())
	{
		return false;
	}
	const TArray<FPlaceHouse>& Houses = Built->Data.Houses;
	const int32 First = Random.RandHelper(Houses.Num());
	for (int32 Next = 0; Next < Houses.Num(); ++Next)
	{
		const FPlaceHouse& House = Houses[(First + Next) % Houses.Num()];
		const double Distance = FVector2D::Distance(House.Middle, FVector2D(Near));
		const bool bHome = House.Kind == EPlaceHouse::House || House.Kind == EPlaceHouse::Industrial || House.Kind == EPlaceHouse::Public;
		if (!bHome || Distance < MinDistance || Distance > MaxDistance || House.Area < 25.0 || House.Damage == EPlaceDamage::Ruin || House.Damage == EPlaceDamage::Rubble)
		{
			continue;
		}
		const int32 Corners = House.Foot.Num();
		const int32 FirstWall = Random.RandHelper(Corners);
		for (int32 Turn = 0; Turn < Corners; ++Turn)
		{
			const FVector2D& From = House.Foot[(FirstWall + Turn) % Corners];
			const FVector2D& To = House.Foot[(FirstWall + Turn + 1) % Corners];
			const FVector2D Along = (To - From).GetSafeNormal();
			const FVector2D Out(Along.Y, -Along.X);
			const FVector2D Wall = (From + To) * 0.5;
			const FVector2D Inside = Wall - Out * 150.0;
			if (FVector2D::Distance(From, To) < 250.0 || !House.Contains(Inside) || House.Contains(Wall + Out * 50.0))
			{
				continue;
			}
			// The squares right beside a house are closed, so the street begins a few steps out
			for (double Way = 150.0; Way <= 750.0; Way += 100.0)
			{
				const FVector2D Door = Wall + Out * Way;
				if (Built->Grid.IsReachable(Door))
				{
					OutDoor = FVector(Door, GroundZ(Door.X, Door.Y));
					OutInside = FVector(Inside, GroundZ(Inside.X, Inside.Y));
					return true;
				}
			}
		}
	}
	return false;
}

bool APlaceWorld::FindRoadPoint(const FVector& Near, float MinDistance, float MaxDistance, FRandomStream& Random, FVector& OutPoint) const
{
	FVector2D Found;
	if (!Built || !Built->Grid.FindPoint(FVector2D(Near), MinDistance, MaxDistance, true, Random, Found))
	{
		return false;
	}
	OutPoint = FVector(Found, GroundZ(Found.X, Found.Y));
	return true;
}

APlaceWorld::FBuiltPointer APlaceWorld::Make(const FString& File, bool bNight)
{
	const double Start = FPlatformTime::Seconds();
	const FBuiltPointer Result = MakeShared<FPlaceBuilt, ESPMode::ThreadSafe>();
	FPlaceBuilt& It = *Result;
	It.Data.bNight = bNight;
	if (!It.Data.Load(File))
	{
		// The mission waits for a place, so any other one is better than none. If all fail it stays an empty plain
		const FString Folder = FPaths::ProjectContentDir() / TEXT("Places");
		TArray<FString> Others;
		IFileManager::Get().FindFiles(Others, *(Folder / TEXT("*.json")), true, false);
		Others.Sort();
		for (const FString& Other : Others)
		{
			if (Other != TEXT("index.json") && Other != FPaths::GetCleanFilename(File) && It.Data.Load(Folder / Other))
			{
				UE_LOG(LogGunship, Warning, TEXT("Took %s instead of %s"), *Other, *File);
				break;
			}
		}
	}
	const double Loaded = FPlatformTime::Seconds();
	const FPlaceData& Data = It.Data;
	It.Grid.Build(Data);
	const double Walked = FPlatformTime::Seconds();

	const int32 GroundSide = PlaceModels::NumGroundChunks(Data);
	It.Ground.SetNum(GroundSide * GroundSide);
	ParallelFor(It.Ground.Num(), [&](int32 Index)
	{
		FLowPoly Model;
		PlaceModels::AddGround(Model, Data, Index / GroundSide, Index % GroundSide);
		It.Ground[Index] = Model.MakeDynamic();
	});

	It.Hills.SetNum(Data.bSea ? 2 : 1);
	{
		FLowPoly Model;
		PlaceModels::AddHills(Model, Data);
		It.Hills[0] = Model.MakeDynamic();
	}
	if (Data.bSea)
	{
		FLowPoly Model;
		PlaceModels::AddSea(Model, Data);
		It.Hills[1] = Model.MakeDynamic();
	}

	TArray<FLowPoly> Roads;
	Roads.SetNum(PlaceWorldLocal::RoadParts * PlaceWorldLocal::RoadParts);
	PlaceModels::AddRoads(Roads, PlaceWorldLocal::RoadParts, Data);
	It.Roads.SetNum(Roads.Num());
	ParallelFor(Roads.Num(), [&](int32 Index)
	{
		It.Roads[Index] = Roads[Index].MakeDynamic();
	});

	TArray<TArray<int32>> Lists;
	Lists.SetNum(Data.NumHouseChunks() * Data.NumHouseChunks());
	for (int32 House = 0; House < Data.Houses.Num(); ++House)
	{
		Lists[Data.Houses[House].Chunk].Add(House);
	}
	It.Houses.SetNum(Lists.Num());
	ParallelFor(Lists.Num(), [&](int32 Index)
	{
		if (Lists[Index].Num() > 0)
		{
			FLowPoly Model;
			for (const int32 House : Lists[Index])
			{
				PlaceModels::AddHouse(Model, Data, Data.Houses[House]);
			}
			It.Houses[Index] = Model.MakeDynamic();
		}
	});
	UE_LOG(LogGunship, Log, TEXT("Made %s: %d houses. Read %.2f s, grid %.2f s, models %.2f s"), *Data.Name, Data.Houses.Num(), Loaded - Start, Walked - Loaded, FPlatformTime::Seconds() - Walked);
	return Result;
}

void APlaceWorld::LoadPlace(FName Id)
{
	Clear();
	const UGunshipHub* Hub = UGunshipHub::Get(this);
	const bool bNight = !Hub || Hub->bNight;
	const FString File = PlaceFiles::GetFile(Id);
	PlaceName = FText::FromString(Id.ToString().ToUpper());
	StartTime = FPlatformTime::Seconds();
	Step = EStep::Making;
	Making = Async(EAsyncExecution::Thread, [File, bNight]() { return Make(File, bNight); });
}

void APlaceWorld::Clear()
{
	const auto Remove = [](auto& List)
	{
		for (const auto& Piece : List)
		{
			if (Piece)
			{
				Piece->DestroyComponent();
			}
		}
		List.Reset();
	};
	Remove(Pieces);
	Remove(HousePieces);
	Remove(TreePieces);
	Remove(CarPieces);
	if (Wrecks)
	{
		Wrecks->DestroyComponent();
		Wrecks = nullptr;
	}
	if (CraterPiece)
	{
		CraterPiece->DestroyComponent();
		CraterPiece = nullptr;
	}
	// Whatever is still being made keeps its own data and is thrown away
	Built.Reset();
	Making = TFuture<FBuiltPointer>();
	ChunksToRebuild.Reset();
	TankFires.Reset();
	Rebuilds.Reset();
	Craters.Reset();
	bCratersChanged = false;
	NextPiece = 0;
	Step = EStep::Nothing;
}

UPlaceMeshComponent* APlaceWorld::AddPiece(bool bSolid, bool bShadow)
{
	UPlaceMeshComponent* Piece = NewObject<UPlaceMeshComponent>(this);
	if (!bSolid)
	{
		Piece->MakeHollow();
	}
	Piece->SetupAttachment(GetRootComponent());
	Piece->SetCastShadow(bShadow);
	LowPoly::Prepare(*Piece);
	Piece->RegisterComponent();
	return Piece;
}

UInstancedStaticMeshComponent* APlaceWorld::AddCopies(UStaticMesh* Mesh, bool bShadow)
{
	UInstancedStaticMeshComponent* Copies = NewObject<UInstancedStaticMeshComponent>(this);
	Copies->SetMobility(EComponentMobility::Static);
	Copies->SetStaticMesh(Mesh);
	Copies->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Copies->SetGenerateOverlapEvents(false);
	Copies->SetCanEverAffectNavigation(false);
	Copies->SetCastShadow(bShadow);
	Copies->SetupAttachment(GetRootComponent());
	Copies->RegisterComponent();
	return Copies;
}

bool APlaceWorld::ShowSome()
{
	FPlaceBuilt& It = *Built;
	const int32 Ground = It.Ground.Num(), Hills = Ground + It.Hills.Num(), Roads = Hills + It.Roads.Num(), Houses = Roads + It.Houses.Num();
	const double Until = FPlatformTime::Seconds() + PlaceWorldLocal::ShowBudget;
	while (NextPiece < Houses && FPlatformTime::Seconds() < Until)
	{
		const int32 Index = NextPiece++;
		if (Index < Hills)
		{
			UPlaceMeshComponent* Piece = AddPiece(true, false);
			Piece->Show(MoveTemp(Index < Ground ? It.Ground[Index] : It.Hills[Index - Ground]));
			Pieces.Add(Piece);
		}
		else if (Index < Roads)
		{
			UE::Geometry::FDynamicMesh3& Mesh = It.Roads[Index - Hills];
			if (Mesh.TriangleCount() > 0)
			{
				UPlaceMeshComponent* Piece = AddPiece(false, false);
				Piece->Show(MoveTemp(Mesh));
				Pieces.Add(Piece);
			}
		}
		else
		{
			UE::Geometry::FDynamicMesh3& Mesh = It.Houses[Index - Roads];
			UPlaceMeshComponent* Piece = nullptr;
			if (Mesh.TriangleCount() > 0)
			{
				Piece = AddPiece(true, true);
				Piece->Show(MoveTemp(Mesh));
			}
			HousePieces.Add(Piece);
		}
	}
	if (NextPiece < Houses)
	{
		return false;
	}
	ShowTreesAndCars();
	CraterPiece = AddPiece(false, false);
	It.Ground.Empty();
	It.Hills.Empty();
	It.Roads.Empty();
	It.Houses.Empty();
	return true;
}

void APlaceWorld::ShowTreesAndCars()
{
	FPlaceData& Data = Built->Data;
	// Four kinds, once in the town with shadows and once around it without
	TArray<FTransform> Places[8];
	for (FPlaceTree& Tree : Data.Trees)
	{
		const bool bOutside = FMath::Max(FMath::Abs(Tree.Location.X), FMath::Abs(Tree.Location.Y)) > Data.Extent;
		const int32 Group = Tree.Kind + (bOutside ? 4 : 0);
		// Any direction, but always the same one
		const double Turn = FMath::Fmod(Tree.Location.X * 0.37 + Tree.Location.Y * 0.73, 360.0);
		Tree.Component = Group;
		Tree.Instance = Places[Group].Add(FTransform(FRotator(0.0, Turn, 0.0), Tree.Location, FVector(Tree.Scale)));
	}
	for (int32 Group = 0; Group < 8; ++Group)
	{
		UInstancedStaticMeshComponent* Copies = nullptr;
		if (Places[Group].Num() > 0)
		{
			Copies = AddCopies(PlaceModels::GetTree(Data.Biome, Group % 4), Group < 4 && Group != 2);
			Copies->AddInstances(Places[Group], false, true);
		}
		TreePieces.Add(Copies);
	}

	TArray<FTransform> Parked[4];
	for (FPlaceCar& Car : Data.Cars)
	{
		Car.Instance = Parked[Car.Model].Add(FTransform(FRotator(0.0, Car.Yaw, 0.0), Car.Location));
	}
	for (int32 Model = 0; Model < 4; ++Model)
	{
		UInstancedStaticMeshComponent* Copies = nullptr;
		if (Parked[Model].Num() > 0)
		{
			Copies = AddCopies(PlaceModels::GetCar(Model), true);
			Copies->AddInstances(Parked[Model], false, true);
		}
		CarPieces.Add(Copies);
	}
	Wrecks = AddCopies(PlaceModels::GetWreck(), true);
	Heat::Set(Wrecks, 0.45f);
}

void APlaceWorld::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	switch (Step)
	{
	case EStep::Making:
		if (Making.IsValid() && Making.IsReady())
		{
			Built = Making.Get();
			Making = TFuture<FBuiltPointer>();
			if (!Built->Data.Name.IsEmpty())
			{
				PlaceName = FText::FromString(Built->Data.Name.ToUpper());
			}
			Step = EStep::Showing;
		}
		break;
	case EStep::Showing:
		if (ShowSome())
		{
			CookStart = FPlatformTime::Seconds();
			Step = EStep::Cooking;
		}
		break;
	case EStep::Cooking:
	{
		int32 Missing = 0;
		for (const UPlaceMeshComponent* Piece : Pieces)
		{
			Missing += Piece && !Piece->IsCollisionReady() ? 1 : 0;
		}
		const bool bLate = FPlatformTime::Seconds() - CookStart > 20.0;
		if (Missing == 0 || bLate)
		{
			if (Missing > 0)
			{
				UE_LOG(LogGunship, Error, TEXT("%d pieces of ground still have no collision, going on without"), Missing);
			}
			Step = EStep::Ready;
			UE_LOG(LogGunship, Log, TEXT("%s is ready after %.1f s"), *PlaceName.ToString(), FPlatformTime::Seconds() - StartTime);
			if (UGunshipHub* Hub = UGunshipHub::Get(this))
			{
				Hub->OnPlaceReady.Broadcast();
			}
		}
		break;
	}
	case EStep::Ready:
		BurnTanks(DeltaSeconds);
		RebuildSome();
		break;
	default:
		break;
	}
}

void APlaceWorld::HandleBlast(const FBlast& Blast)
{
	if (Step != EStep::Ready)
	{
		return;
	}
	// A guest's houses come from the host, so that both always see the same town
	if (!UGunshipHub::IsGuest(this))
	{
		HurtHouses(Blast);
	}
	if (Blast.Weapon != EGunWeapon::Gun25)
	{
		AddCrater(Blast);
	}
	HurtTreesAndCars(Blast);
}

void APlaceWorld::HurtHouses(const FBlast& Blast)
{
	// Small rounds mostly leave holes
	const float Strength = Blast.Weapon == EGunWeapon::Gun25 ? 0.25f : 1.f;
	const FVector2D Where(Blast.Location);
	UGunshipHub* Hub = UGunshipHub::Get(this);
	TArray<int32> Fallen, Tanks;
	TArray<FPlaceHouse>& Houses = Built->Data.Houses;
	for (int32 Index = 0; Index < Houses.Num(); ++Index)
	{
		FPlaceHouse& House = Houses[Index];
		if (House.Damage == EPlaceDamage::Rubble || FVector2D::DistSquared(House.Middle, Where) > FMath::Square(House.Reach + Blast.Radius))
		{
			continue;
		}
		const double Aside = House.Contains(Where) ? 0.0 : House.DistanceSquaredToEdge(Where);
		const double Above = FMath::Max3(Blast.Location.Z - House.Top, House.Base - Blast.Location.Z, 0.0);
		const double Near = 1.0 - FMath::Sqrt(Aside + Above * Above) / FMath::Max(Blast.Radius, 1.f);
		if (Near <= 0.0)
		{
			continue;
		}
		// Steeper than for people, or one shell would flatten the whole block
		House.Health -= static_cast<float>(Blast.Damage * Strength * Near * Near);
		const float Left = House.Health / House.FullHealth;
		const EPlaceDamage New = Left <= 0.f ? EPlaceDamage::Rubble : Left < 0.35f ? EPlaceDamage::Ruin : Left < 0.7f ? EPlaceDamage::Burnt : EPlaceDamage::Whole;
		if (New != House.Damage)
		{
			House.Damage = New;
			ChunksToRebuild.AddUnique(House.Chunk);
			if (Hub)
			{
				Hub->OnHouse.Broadcast(Index, static_cast<uint8>(New));
			}
			if (New == EPlaceDamage::Rubble)
			{
				Fallen.Add(Index);
			}
		}
		if (PlaceWorldLocal::IsFuelTank(House))
		{
			Tanks.Add(Index);
		}
	}
	for (const int32 Index : Tanks)
	{
		HurtTank(Index, Blast);
	}
	for (const int32 Index : Fallen)
	{
		Built->Grid.Open(Built->Data, Index);
	}
	if (Hub)
	{
		for (const int32 Index : Fallen)
		{
			const FPlaceHouse& House = Houses[Index];
			Hub->OnCollapse.Broadcast(FVector(House.Middle, House.Ground));
		}
	}
}

void APlaceWorld::SetHouse(int32 Index, uint8 Damage, bool bLoud)
{
	if (Step != EStep::Ready || !Built->Data.Houses.IsValidIndex(Index) || Damage > static_cast<uint8>(EPlaceDamage::Rubble))
	{
		return;
	}
	FPlaceHouse& House = Built->Data.Houses[Index];
	const EPlaceDamage New = static_cast<EPlaceDamage>(Damage);
	if (House.Damage == New)
	{
		return;
	}
	House.Damage = New;
	ChunksToRebuild.AddUnique(House.Chunk);
	if (New == EPlaceDamage::Rubble)
	{
		Built->Grid.Open(Built->Data, Index);
		UGunshipHub* Hub = UGunshipHub::Get(this);
		if (Hub && bLoud)
		{
			Hub->OnCollapse.Broadcast(FVector(House.Middle, House.Ground));
		}
	}
}

void APlaceWorld::HurtTank(int32 Index, const FBlast& Blast)
{
	const FPlaceHouse& House = Built->Data.Houses[Index];
	FTankFire& Fire = TankFires.FindOrAdd(Index);
	const int32 Stage = House.Damage == EPlaceDamage::Rubble ? 3 : House.Damage == EPlaceDamage::Whole ? 1 : 2;
	Fire.Cause = Blast;
	// A burst of small rounds makes a few holes, not twenty-five each second
	if (Stage <= Fire.Stage && (Stage == 3 || Fire.SinceLeak < 0.4f))
	{
		return;
	}
	Fire.Stage = FMath::Max(Stage, Fire.Stage);
	Fire.SinceLeak = 0.f;
	if (Stage == 3)
	{
		Fire.Fuse = FMath::FRandRange(0.04f, 0.2f);
	}
	FTankHurt Hurt;
	Hurt.Id = Index;
	Hurt.Stage = Fire.Stage;
	Hurt.Middle = FVector(House.Middle, House.Ground);
	Hurt.Radius = static_cast<float>(House.Reach);
	Hurt.Height = static_cast<float>(House.Top - House.Ground);
	FVector2D Way = (FVector2D(Blast.Location) - House.Middle).GetSafeNormal();
	if (Way.IsNearlyZero())
	{
		Way = FVector2D(1.0, 0.0);
	}
	// On the roof it comes out at the top, otherwise through the wall
	const bool bRoof = Blast.Location.Z > House.Top - 60.0;
	const double Along = bRoof ? FMath::Min(FVector2D::Distance(FVector2D(Blast.Location), House.Middle), House.Reach * 0.85) : House.Reach;
	Hurt.Leak = FVector(House.Middle + Way * Along, FMath::Clamp(Blast.Location.Z, House.Ground + 150.0, House.Top + 30.0));
	Hurt.Out = bRoof ? FVector(Way * 0.3, 1.0).GetSafeNormal() : FVector(Way, 0.35).GetSafeNormal();
	if (UGunshipHub* Hub = UGunshipHub::Get(this))
	{
		Hub->OnTank.Broadcast(Hurt);
	}
}

void APlaceWorld::BurnTanks(float DeltaSeconds)
{
	// Going off hurts other tanks, which adds to the map: so first look, then act
	TArray<int32, TInlineAllocator<8>> Burnt, Blown;
	for (TPair<int32, FTankFire>& Pair : TankFires)
	{
		FTankFire& Fire = Pair.Value;
		Fire.SinceLeak += DeltaSeconds;
		if (Fire.Fuse >= 0.f)
		{
			Fire.Fuse -= DeltaSeconds;
			if (Fire.Fuse < 0.f)
			{
				Blown.Add(Pair.Key);
			}
		}
		else if (Fire.Stage == 2)
		{
			FPlaceHouse& House = Built->Data.Houses[Pair.Key];
			House.Health -= House.FullHealth * 0.05f * DeltaSeconds;
			if (House.Health <= 0.f)
			{
				Burnt.Add(Pair.Key);
			}
		}
	}
	UGunshipHub* Hub = UGunshipHub::Get(this);
	for (const int32 Index : Burnt)
	{
		FPlaceHouse& House = Built->Data.Houses[Index];
		House.Damage = EPlaceDamage::Rubble;
		ChunksToRebuild.AddUnique(House.Chunk);
		Built->Grid.Open(Built->Data, Index);
		const FBlast Cause = TankFires[Index].Cause;
		HurtTank(Index, Cause);
		if (Hub)
		{
			Hub->OnHouse.Broadcast(Index, static_cast<uint8>(House.Damage));
			Hub->OnCollapse.Broadcast(FVector(House.Middle, House.Ground));
		}
	}
	for (const int32 Index : Blown)
	{
		const FPlaceHouse& House = Built->Data.Houses[Index];
		FBlast Blast = TankFires[Index].Cause;
		// As loud and bright as the howitzer. Whoever lit it gets the credit, and the blame
		Blast.Weapon = Blast.Weapon == EGunWeapon::Ground ? EGunWeapon::Ground : EGunWeapon::Gun105;
		Blast.Location = FVector(House.Middle, House.Ground + 150.0);
		Blast.Radius = 2600.f;
		Blast.Damage = 700.f;
		if (Hub)
		{
			Hub->Explode(Blast);
		}
		// The burning fuel reaches farther than the bang, but only cooks other buildings
		Blast.Radius = 5200.f;
		Blast.Damage = 2300.f;
		HurtHouses(Blast);
	}
}

bool APlaceWorld::FindFuelTank(const FVector& Near, FVector& OutPoint) const
{
	double Best = UE_DOUBLE_BIG_NUMBER;
	if (Step == EStep::Ready)
	{
		for (const FPlaceHouse& House : Built->Data.Houses)
		{
			const double Away = FVector2D::DistSquared(House.Middle, FVector2D(Near));
			if (Away < Best && House.Damage != EPlaceDamage::Rubble && PlaceWorldLocal::IsFuelTank(House))
			{
				Best = Away;
				OutPoint = FVector(House.Middle, House.Ground);
			}
		}
	}
	return Best < UE_DOUBLE_BIG_NUMBER;
}

void APlaceWorld::HurtTreesAndCars(const FBlast& Blast)
{
	FPlaceData& Data = Built->Data;
	if (Blast.Weapon != EGunWeapon::Gun25)
	{
		TSet<UInstancedStaticMeshComponent*> Changed;
		for (FPlaceTree& Tree : Data.Trees)
		{
			// Rocks and bushes do not fall over
			if (Tree.bDown || Tree.Kind >= 2 || Blast.DamageAt(Tree.Location + FVector(0.0, 0.0, 150.0)) < 45.f)
			{
				continue;
			}
			UInstancedStaticMeshComponent* Copies = TreePieces.IsValidIndex(Tree.Component) ? TreePieces[Tree.Component].Get() : nullptr;
			if (!Copies)
			{
				continue;
			}
			Tree.bDown = true;
			FVector Away = (Tree.Location - Blast.Location).GetSafeNormal2D();
			if (Away.IsNearlyZero())
			{
				Away = FVector::ForwardVector;
			}
			const FQuat Fall(FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal(), FMath::DegreesToRadians(84.0));
			Copies->UpdateInstanceTransform(Tree.Instance, FTransform(Fall, Tree.Location + FVector(0.0, 0.0, 20.0), FVector(Tree.Scale)), true, false, true);
			Changed.Add(Copies);
		}
		for (UInstancedStaticMeshComponent* Copies : Changed)
		{
			Copies->MarkRenderStateDirty();
		}
	}
	for (FPlaceCar& Car : Data.Cars)
	{
		const float Damage = Car.Health > 0.f ? Blast.DamageAt(Car.Location + FVector(0.0, 0.0, 70.0)) : 0.f;
		if (Damage <= 0.f)
		{
			continue;
		}
		Car.Health -= Damage;
		if (Car.Health <= 0.f && CarPieces.IsValidIndex(Car.Model) && CarPieces[Car.Model] && Wrecks)
		{
			// Too small to see is as good as gone, and the others keep their numbers
			CarPieces[Car.Model]->UpdateInstanceTransform(Car.Instance, FTransform(FQuat::Identity, Car.Location, FVector(0.001)), true, true, true);
			Wrecks->AddInstance(FTransform(FRotator(0.0, Car.Yaw, 0.0), Car.Location), true);
		}
	}
}

void APlaceWorld::AddCrater(const FBlast& Blast)
{
	const double Radius = Blast.Weapon == EGunWeapon::Gun105 ? 850.0 : Blast.Weapon == EGunWeapon::Gun40 ? 260.0 : 180.0;
	const FVector2D Where(Blast.Location);
	if (Blast.Location.Z - GroundZ(Where.X, Where.Y) > 250.0 || FMath::Max(FMath::Abs(Where.X), FMath::Abs(Where.Y)) > Built->Data.Near.Half || (Built->Data.bSea && Blast.Location.Z < Built->Data.Sea + 20.0))
	{
		return;
	}
	for (const FCrater& Old : Craters)
	{
		if (Old.Radius >= Radius && FVector2D::DistSquared(Old.Where, Where) < FMath::Square(Radius * 0.5))
		{
			// Black already
			return;
		}
	}
	if (Craters.Num() >= PlaceWorldLocal::MostCraters)
	{
		// The oldest small one goes, big ones only if there is nothing else
		const int32 Small = Craters.IndexOfByPredicate([](const FCrater& Each) { return Each.Radius < 500.0; });
		Craters.RemoveAt(FMath::Max(Small, 0));
	}
	Craters.Add(FCrater{Where, Radius, FMath::Rand()});
	bCratersChanged = true;
}

void APlaceWorld::RebuildSome()
{
	if (bCratersChanged && CraterPiece)
	{
		bCratersChanged = false;
		FLowPoly Model;
		for (const FCrater& Crater : Craters)
		{
			PlaceModels::AddCrater(Model, Built->Data, Crater.Where, Crater.Radius, Crater.Seed);
		}
		CraterPiece->Show(Model.MakeDynamic());
	}

	bool bShown = false;
	for (int32 Index = 0; Index < Rebuilds.Num() && !bShown; ++Index)
	{
		if (Rebuilds[Index].Mesh.IsReady())
		{
			const FMeshPointer Mesh = Rebuilds[Index].Mesh.Get();
			const int32 Chunk = Rebuilds[Index].Chunk;
			if (Mesh && HousePieces.IsValidIndex(Chunk) && HousePieces[Chunk])
			{
				HousePieces[Chunk]->Show(MoveTemp(*Mesh));
			}
			Rebuilds.RemoveAt(Index);
			bShown = true;
		}
	}
	for (int32 Index = 0; Index < ChunksToRebuild.Num() && Rebuilds.Num() < 3; ++Index)
	{
		const int32 Chunk = ChunksToRebuild[Index];
		if (Rebuilds.ContainsByPredicate([Chunk](const FRebuild& Each) { return Each.Chunk == Chunk; }))
		{
			// Its last picture is not up yet
			continue;
		}
		ChunksToRebuild.RemoveAt(Index--);
		// Copies, because the houses go on being hit meanwhile. The heights never change
		TArray<FPlaceHouse> Houses;
		for (const FPlaceHouse& House : Built->Data.Houses)
		{
			if (House.Chunk == Chunk)
			{
				Houses.Add(House);
			}
		}
		FRebuild& Rebuild = Rebuilds.AddDefaulted_GetRef();
		Rebuild.Chunk = Chunk;
		Rebuild.Mesh = Async(EAsyncExecution::ThreadPool, [Data = Built, Houses = MoveTemp(Houses)]()
		{
			FLowPoly Model;
			for (const FPlaceHouse& House : Houses)
			{
				PlaceModels::AddHouse(Model, Data->Data, House);
			}
			const FMeshPointer Mesh = MakeShared<UE::Geometry::FDynamicMesh3, ESPMode::ThreadSafe>(Model.MakeDynamic());
			return Mesh;
		});
	}
}
