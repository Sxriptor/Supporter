#include "Units/DinghyUnit.h"
#include "Units/UnitForce.h"
#include "Shared/LowPoly.h"
#include "Components/StaticMeshComponent.h"
#include "Gunship.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

namespace Dinghy
{
	const FLinearColor Rubber(.035f,.044f,.04f), Seam(.014f,.017f,.016f), Deck(.095f,.11f,.08f);
	const FLinearColor Jacket(.12f,.084f,.05f), Scarf(.47f,.036f,.018f);

	UStaticMesh* Hull()
	{
		return LowPoly::GetMesh(TEXT("PatrolDinghy"), [](FLowPoly& M)
		{
			M.AddBox({-24,0,1},{376,150,20},Rubber);
			M.AddBox({-200,0,23},{12,154,65},Deck);
			for (int Side : {-1,1})
			{
				const double Y = Side*86.;
				const FVector Curve[] = {{-212,Y,19},{130,Y,19},{184,Y*.78,27},{218,Y*.35,37},{218,0,37}};
				const double Radii[] = {28,29,29,28,28};
				M.AddNoodle(Curve,Radii,Rubber,16);
				for (double X : {-165.,-65.,35.,135.})
				{
					M.AddBar({X-3,Y,19},{X+3,Y,19},30,30,Seam,16);
					M.AddBox({X,Y,49},{12,9,6},Deck);
					if (X<135)
					{
						M.AddBar({X,Y,51},{X+50,Y,44},1.6,1.6,Deck);
						M.AddBar({X+50,Y,44},{X+100,Y,51},1.6,1.6,Deck);
					}
				}
				M.AddBar({-210,Y,19},{-244,Y,19},28,9,Rubber,16);
			}
			for (double X : {-141.,65.}) M.AddBox({X,0,42},{40,148,8},Deck);
			M.AddBox({-35,0,30},{62,62,38},Deck);
			for (double X : {-55.,-15.}) M.AddBox({X,0,50},{6,64,3},Seam);
			// Coxswain faces forward with one arm aft on the port tiller.
			M.AddEgg({-141,0,78},{19,24,33},Jacket);
			M.AddEgg({-140,0,121},{14,13,16},Scarf);
			M.AddEgg({-142,0,131},{16,15,10},Rubber);
			M.AddBar({-140,-20,96},{-161,-32,69},8,6,Jacket);
			M.AddBar({-140,20,96},{-109,26,62},8,6,Jacket);
			for (double Y : {-12.,12.,-56.,-32.,32.,56.})
			{
				const double X = FMath::Abs(Y)<20 ? -141 : 65;
				M.AddBar({X,Y,53},{X+38,Y,53},11,9,Jacket);
				M.AddBar({X+38,Y,53},{X+31,Y,18},9,7,Jacket);
				M.AddBox({X+38,Y,17},{25,15,12},Seam);
			}
		});
	}

	UStaticMesh* Rifleman()
	{
		return LowPoly::GetMesh(TEXT("DinghyGunner"), [](FLowPoly& M)
		{
			M.AddEgg({0,0,26},{19,23,32},Jacket);
			M.AddBox({4,0,33},{34,43,36},Deck);
			M.AddEgg({3,0,68},{14,13,16},Scarf);
			M.AddEgg({1,0,78},{16,16,10},Rubber);
			M.AddBox({15,0,70},{6,23,7},Seam);
			M.AddBar({0,18,44},{31,9,44},8,6,Jacket);
			M.AddBar({0,-18,44},{51,7,48},8,6,Jacket);
			M.AddEgg({31,9,45},{7,6,7},Rubber);
			M.AddEgg({51,7,48},{7,6,6},Rubber);
			M.AddBox({37,10,53},{62,9,10},Seam);
			M.AddBox({36,10,43},{10,7,16},Rubber);
			M.AddBar({65,10,54},{95,10,54},3,2,Seam);
		});
	}
}

void ADinghyUnit::Setup(AUnitForce& OwnerForce, EUnitKind Type, ETeam Side, int32 Id)
{
	Super::Setup(OwnerForce,Type,Side,Id);
	Course = Yaw;
	if (GetNetMode() != NM_DedicatedServer)
	{
		UStaticMesh* Spray = LowPoly::GetMesh(TEXT("DinghyFoam"),[](FLowPoly& M)
		{
			const FLinearColor White(.48f,.68f,.69f,.88f);
			M.AddEgg({0,0,0},{46,12,3},White);
			M.AddEgg({-16,17,1},{18,5,2},White);
			M.AddEgg({22,-14,2},{11,5,3},White);
		});
		for (int32 I=0; I<UE_ARRAY_COUNT(FoamBorn); ++I)
		{
			UStaticMeshComponent* Patch = AddPart(Base,Spray,FVector::ZeroVector,0.f,false);
			Patch->SetAbsolute(true,true,true);
			Patch->SetVisibility(false);
			Foam.Add(Patch);
		}
	}
#if !UE_BUILD_SHIPPING
	if (HasAuthority() && FParse::Param(FCommandLine::Get(), TEXT("BoatCam")))
	{
		UCameraComponent* Inspection = NewObject<UCameraComponent>(this);
		Inspection->SetupAttachment(Base);
		Inspection->SetRelativeLocation({-490,630,325});
		Inspection->SetRelativeRotation(FVector(490,-630,-250).Rotation());
		Inspection->SetFieldOfView(50.f);
		Inspection->RegisterComponent();
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetViewTarget(this);
	}
#endif
	Health = MaxHealth = 120;
	SetBox({238,112,69});
	AddPart(Base,Dinghy::Hull(),FVector::ZeroVector,.22f,true);
	Motor = AddPart(Base,LowPoly::GetMesh(TEXT("DinghyOutboard"),[](FLowPoly& M)
	{
		M.AddBox({0,0,56},{50,44,52},Dinghy::Seam);
		M.AddEgg({0,0,77},{26,23,15},Dinghy::Rubber);
		M.AddBox({0,0,57},{51,45,6},Dinghy::Scarf);
		M.AddBar({0,0,35},{0,0,-43},13,7,Dinghy::Rubber);
		M.AddBar({-26,0,-37},{15,0,-37},8,4,Dinghy::Seam);
		M.AddBox({-25,0,-37},{5,10,48},Dinghy::Deck);
		M.AddBar({15,-16,62},{65,-32,69},5,4,Dinghy::Rubber);
	}),{-226,0,0},.93f,true);
	for (double Y : {-44.,44.}) Gunners.Add(AddPart(Base,Dinghy::Rifleman(),{65,Y,53},.86f,true));
}

bool ADinghyUnit::CanFloat(const APlaceBase& Place, const FVector& At, double Heading, double& Z)
{
	if (!Place.WaterSurface(At,Z)) return false;
	const FVector Forward = FRotator(0,Heading,0).Vector();
	const FVector Right(-Forward.Y,Forward.X,0);
	for (double X : {-260.,-130.,0.,130.,260.})
	{
		for (double Y : {-120.,0.,120.})
		{
			double Level;
			if (!Place.WaterSurface(At+Forward*X+Right*Y,Level) || FMath::Abs(Level-Z)>24.) return false;
		}
	}
	return true;
}

void ADinghyUnit::Think(float Gap)
{
	float Range;
	Target = GetForce().FindEnemy(*this,Range);
	if (AvoidFor>0) return;
	const APlaceBase* Place = GetForce().FindPlace();
	if (!Place) return;
	const FVector P = GetActorLocation();
	// Test a little over a second ahead, then choose a clear side before running aground.
	const double Reach = FMath::Max(550., Speed*1.35);
	auto Clear = [&](double Angle)
	{
		const FVector Ahead = FRotator(0,Angle,0).Vector();
		double Level;
		for (double D = 175.; D < Reach; D += 175.)
			if (!CanFloat(*Place,P+Ahead*D,Angle,Level)) return false;
		return true;
	};
	if (!Clear(Yaw))
	{
		for (double Offset : {55.,-55.,95.,-95.,145.,-145.,180.})
		{
			if (!Clear(Yaw+Offset)) continue;
			Course = Yaw+Offset;
			AvoidFor = float(FMath::Abs(Offset)/60.+.7);
			return;
		}
	}
	if (!Target.IsValid()) return;
	const FVector Way = Target->GetActorLocation()-GetActorLocation();
	Course = Way.Rotation().Yaw + (Range<4500 ? 105 : Range<8000 ? 55 : 0);
}

void ADinghyUnit::Live(float Dt)
{
	const APlaceBase* Place = GetForce().FindPlace();
	if (!Place) return;
	FVector P = GetActorLocation();
	AvoidFor -= Dt;
	for (double Left=Dt; Left>1.e-7;)
	{
		const double H = FMath::Min(Left,1./60.);
		Left -= H;
		const double Error = FMath::FindDeltaAngleDegrees(double(Yaw),Course);
		const double Power = FMath::Abs(Error)>45 ? 250. : 940.;
		Speed += float((340.*(Power-Speed)/Power - .00014*Speed*Speed)*H);
		TurnRate += (FMath::Clamp(Error*2.,-62.,62.)-TurnRate)*(1.-FMath::Exp(-5.*H));
		const double Heading = Yaw+TurnRate*H;
		const FVector Forward = FRotator(0,Heading,0).Vector();
		const FVector Next = P+Forward*(Speed*H);
		double Level;
		if (!CanFloat(*Place,Next,Heading,Level))
		{
			Speed = 0;
			if (AvoidFor<=0)
			{
				Course = Yaw+155.;
				AvoidFor = 4.f;
			}
			// Never rotate the bow through a bank.
			if (!CanFloat(*Place,P,Heading,Level))
			{
				const FVector Back = P - FRotator(0,Yaw,0).Vector()*(135.*H);
				if (!CanFloat(*Place,Back,Yaw,Level)) break;
				P = Back;
				continue;
			}
		}
		else P = Next;
		Yaw = float(FRotator::NormalizeAxis(Heading));
		// Damped heave around loaded draft, with planing lift and a short wind swell.
		const auto HeightAt = [&](const FVector& Offset)
		{
			const FVector Probe = P + Offset;
			double Height = Level;
			Place->WaterSurface(Probe,Height);
			return Height + 3.*FMath::Sin(Probe.X*.006+Probe.Y*.003-Clock*2.4);
		};
		const FVector Beam(-Forward.Y,Forward.X,0);
		const double Bow = HeightAt(Forward*180.), Stern = HeightAt(Forward*-180.);
		const double Port = HeightAt(Beam*-90.), Starboard = HeightAt(Beam*90.);
		const double Waterline = (Bow+Stern+Port+Starboard)*.25 + Speed*.007;
		const double Slope = FMath::RadiansToDegrees(FMath::Atan2(Bow-Stern,360.));
		const double CrossSlope = FMath::RadiansToDegrees(FMath::Atan2(Port-Starboard,180.));
		Rise += ((Waterline-P.Z)*64.-Rise*13.)*H;
		P.Z += Rise*H;
		Trim += (Speed*.005+Slope-Trim)*(1.-FMath::Exp(-4.*H));
		Heel += (-TurnRate*Speed*.00022+CrossSlope-Heel)*(1.-FMath::Exp(-5.*H));
	}
	SetActorLocationAndRotation(P,FRotator(Trim,Yaw,Heel));
	AGroundUnit* Enemy = Target.Get();
	if (Enemy && Enemy->IsTarget())
	{
		const FVector Way = Enemy->GetChest()-P;
		AimYaw = FMath::FixedTurn(AimYaw,float(FRotator::NormalizeAxis(Way.Rotation().Yaw-Yaw)),155.f*Dt);
	}
	Pose(Dt);
#if !UE_BUILD_SHIPPING
	if (FMath::FloorToInt(Clock/5.f) != FMath::FloorToInt((Clock-Dt)/5.f) && FParse::Param(FCommandLine::Get(),TEXT("BoatCam")))
	{
		double Surface = 0;
		const bool bValid = CanFloat(*Place,P,Yaw,Surface);
		UE_LOG(LogGunship,Display,TEXT("Dinghy: wet=%d speed=%.1f draft offset=%.1f at %s"), bValid, Speed, P.Z-Surface, *P.ToCompactString());
	}
#endif
	ShotIn -= Dt;
	if (!Enemy || !Enemy->IsTarget() || ShotIn>0) return;
	const int32 Index = NextGun++ % 2;
	ShotIn = Roll(.32f,.65f);
	const FTransform Gun = Gunners[Index]->GetComponentTransform();
	const FVector Muzzle = Gun.TransformPosition({95,10,54});
	const FVector Way = Enemy->GetChest()-Muzzle;
	if (Way.Size()<10500 && FVector::DotProduct(Gun.GetUnitAxis(EAxis::X),Way.GetSafeNormal())>.96 &&
		GetForce().CanSee(Muzzle,Enemy->GetChest(),this))
		GetForce().FireBullet(*this,Muzzle,*Enemy,.027f,9.f);
}

void ADinghyUnit::Wake(float Dt)
{
	if (Foam.IsEmpty()) return;
	const APlaceBase* Place = GetForce().FindPlace();
	if (!Place) return;
	WakeIn -= Dt;
	if (bAlive && Speed>120.f && WakeIn<=0.f)
	{
		WakeIn = FMath::Clamp(54.f/Speed,.075f,.17f);
		const FRotator Level(0,Yaw,0);
		for (double Side : {-1.,1.})
		{
			const int32 I = NextFoam;
			NextFoam = (I+1)%Foam.Num();
			FVector P = GetActorLocation()+Level.RotateVector(FVector(-200,Side*95,0));
			double Z;
			if (!Place->WaterSurface(P,Z)) continue;
			Foam[I]->SetWorldLocationAndRotation(FVector(P.X,P.Y,Z+3),FRotator(0,Yaw-Side*18.,0));
			Foam[I]->SetVisibility(true);
			FoamBorn[I] = Clock;
		}
	}
	for (int32 I=0; I<Foam.Num(); ++I)
	{
		UStaticMeshComponent* Patch = Foam[I];
		if (!Patch->IsVisible()) continue;
		const float Age = Clock-FoamBorn[I];
		const double Side = I%2 ? 1. : -1.;
		FVector P = Patch->GetComponentLocation()+Patch->GetRightVector()*(Side*Dt*105.);
		double Z;
		if (Age>=.9f || !Place->WaterSurface(P,Z))
		{
			Patch->SetVisibility(false);
			continue;
		}
		P.Z = Z+3.;
		Patch->SetWorldLocation(P);
		const double Size = 1.-Age/.9;
		Patch->SetWorldScale3D(FVector(Size,Size,Size));
	}
}

void ADinghyUnit::Pose(float Dt)
{
	Wake(Dt);
	Motor->SetRelativeRotation(FRotator(0,-TurnRate*.35,0));
	for (int32 I=0; I<Gunners.Num(); ++I)
	{
		const double Angle = FMath::Clamp(double(FRotator::NormalizeAxis(AimYaw)),I==0?-110.:-10.,I==0?10.:110.);
		Gunners[I]->SetRelativeRotation(FRotator(0,Angle,0));
	}
}

void ADinghyUnit::Pack(FUnitState& Out) const
{
	Out.Turret = FRotator::CompressAxisToShort(AimYaw);
}

void ADinghyUnit::Unpack(const FUnitState& In)
{
	AimYaw = FRotator::DecompressAxisFromShort(In.Turret);
}

void ADinghyUnit::Mime(float Dt) { Pose(Dt); }

void ADinghyUnit::Dead(float Dt)
{
	Wake(Dt);
	AddActorWorldOffset(FVector(0,0,-36*Dt));
	if (DeadFor>5.f) Retire();
}
