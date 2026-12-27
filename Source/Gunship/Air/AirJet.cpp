#include "Air/AirFlight.h"
#include "Shared/PadInput.h"
#include "Shared/LowPoly.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"

void AAirFlight::JetModel()
{
	LockText = TEXT("KESTREL");
	Body->SetStaticMesh(LowPoly::GetMesh(TEXT("AirDelta"),[](FLowPoly& M)
	{
		const FLinearColor Grey(.23f,.28f,.33f), Dark(.075f,.095f,.12f);
		M.AddBar({-548,0,0},{284,0,0},82,98,Grey,8);
		M.AddBar({284,0,0},{755,0,-20},98,5,Grey,8);
		M.AddBall({225,0,75},{171,64,51},{.025f,.09f,.14f});
		for (int S : {-1,1})
		{
			const double Y = S;
			M.AddBox({-95,Y*248,-15},{212,538,21},Grey,FRotator(0,Y*36,0));
			M.AddBox({-441,Y*136,84},{145,21,210},Dark,FRotator(29,0,Y*19));
			M.AddBox({-455,Y*180,0},{130,240,15},Grey,FRotator(0,Y*25,0));
			M.AddBar({-326,Y*434,-18},{-90,Y*434,-18},13,4,Dark);
			M.AddBox({-95,Y*86,-35},{630,75,80},Dark);
		}
	}));
	Motor->SetStaticMesh(LowPoly::GetMesh(TEXT("AirNozzle"),[](FLowPoly& M)
	{
		for (int S : {-1,1})
			M.AddBar({-565,S*51.,0},{-392,S*51.,0},44,52,{.76f,.29f,.08f,.25f},8);
	}));
	Blades->SetStaticMesh(LowPoly::GetMesh(TEXT("AirBoost"),[](FLowPoly& M)
	{
		M.AddBar({0,0,0},{0,0,310},68,3,{.34f,.62f,1,.08f});
	}));
	Blades->SetRelativeLocation({-561,0,0});
	Blades->SetRelativeRotation(FRotator(-90,0,0));
	Heat::Set(Blades,1.f);
}

void AAirFlight::FlyJet(const FAirCommand& I,float Dt,FRotator& R,const FVector& At)
{
	Throttle = FMath::Clamp(Throttle+I.Forward*Dt*.48f,0.f,1.f);
	EnginePower = FMath::FInterpTo(EnginePower,I.bBoost ? 1.65 : double(Throttle),Dt,1.25);
	const double Home = FMath::Clamp((At.Size2D()-(GetController() ? 260000 : 136000))/42000,0.,1.);
	bReturning = Home>.1;
	const double Delta = FMath::FindDeltaAngleDegrees(R.Yaw,(-At).Rotation().Yaw);
	const double Authority = FMath::Clamp((Airspeed-6500)/5600,.28,1.);
	const double Steer = I.Side+I.Turn/76.;
	const double Bank = FMath::Lerp(FMath::Clamp(Steer,-1.,1.),FMath::Clamp(Delta/32.,-1.,1.),Home);
	const double MaxBank = 42.+37.*FMath::Clamp((Airspeed-7600)/3600.,0.,1.);
	RollRate = FMath::FInterpTo(RollRate,FMath::Clamp((Bank*MaxBank-R.Roll)*4.,-125.,125.)*Authority,Dt,7.);
	R.Roll = FMath::Clamp(R.Roll+RollRate*Dt,-81.,81.);
	const double Rad = FMath::DegreesToRadians(R.Roll);
	const double Load = 1./FMath::Cos(Rad);
	// Coordinated turn: high speeds need more room at the same bank.
	const double Turn = FMath::RadiansToDegrees(981.*FMath::Tan(Rad)/Airspeed)*Authority;
	YawRate = FMath::FInterpTo(YawRate,Turn,Dt,6.);
	R.Yaw += YawRate*Dt;

	const double Low = FMath::Clamp((9600-Airspeed)/2000.,0.,1.);
	// Only the computer is pulled up from the ground
	const double Guard = IsHandFlown() ? 0. : FMath::Clamp((8500-Clearance-Motion.Z*2.)/5200.,0.,1.);
	double Pull = FMath::Clamp(double(I.Pitch)+I.Lift*32,-38.,38.)*Authority;
	Pull = FMath::Lerp(Pull,FMath::Min(Pull,(-9.-R.Pitch)*2.),Low);
	Pull = FMath::Lerp(Pull,FMath::Max(Pull,(8.-R.Pitch)*3.),Guard);
	PitchRate = FMath::FInterpTo(PitchRate,FMath::Clamp(Pull,-38.,42.),Dt,4.);
	R.Pitch = FMath::Clamp(R.Pitch+PitchRate*Dt,-62.,64.);
	const FVector Nose = R.Vector();
	const double Drag = .0000028*Airspeed*Airspeed + 47*(Load*Load-1.) + 6*FMath::Abs(PitchRate);
	const double Thrust = 215 + EnginePower*1190;
	Airspeed = FMath::Clamp(Airspeed+(Thrust-Drag-981*Nose.Z)*Dt,7600.,29800.);
	Motion = Nose*Airspeed;
}

void AAirFlight::Seek(const FAirCommand& I,float Dt)
{
	SeekTime -= Dt;
	AAirFlight* Best = nullptr;
	double Score = .93;
	const FVector At = GetActorLocation();
	for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
	{
		if (!It->bHostile || It->AreFlaresOut() || It->Display.Hull<=0) continue;
		const FVector Way = It->GetActorLocation()-At;
		const double Dot = FVector::DotProduct(Way.GetSafeNormal(),GetActorRotation().Vector());
		if (Dot>Score && Way.Size()<190000)
		{
			Best = *It;
			Score = Dot;
		}
	}
	Locked = Best;
	LockText = FString::Printf(TEXT("KESTREL  %d%%  %s"),int32(Throttle*100),
		SeekTime>0 ? TEXT("REARM") : Best ? PadInput::Say(TEXT("LOCK [MMB]"),TEXT("LOCK [A]")) : TEXT("SEARCH"));
	if (!I.bSeek || !Best || SeekTime>0) return;
	FireRocket(At,(Best->GetActorLocation()-At).GetSafeNormal()*72000,Best);
	SeekTime = 7;
}

FAirCommand AAirFlight::Intercept(UGunshipHub& H,float Dt)
{
	FAirCommand I;
	I.Forward = .35f;
	const FVector Here = GetActorLocation();
	if (!Quarry.IsValid() || Quarry->GetView().Hull<=0)
	{
		Quarry = H.Plane.Get();
		double Distance = Quarry.IsValid() ? FVector::Dist(Here,Quarry->GetActorLocation()) : 1.e9;
		for (APlaneBase* Plane : H.Planes)
		{
			if (!IsValid(Plane) || Plane->GetView().Hull<=0) continue;
			const double Gap = FVector::Dist(Here,Plane->GetActorLocation());
			if (Gap<Distance) { Quarry = Plane; Distance = Gap; }
		}
		for (TActorIterator<AAirFlight> It(GetWorld()); It; ++It)
		{
			if (It->bHostile || It->Display.Hull<=0) continue;
			const double Gap = FVector::Dist(Here,It->GetActorLocation());
			if (Gap<Distance) { Quarry = *It; Distance = Gap; }
		}
	}
	if (!Quarry.IsValid()) return I;
	const FVector Way = Quarry->GetActorLocation()-Here;
	const FRotator Now = GetActorRotation();
	const FRotator Course = (Way-FVector(0,0,8500)).Rotation();
	if (Extend>0)
	{
		I.Pitch = float(-Now.Pitch)*Dt;
		I.bBoost = true;
		return I;
	}
	const double Delta = FMath::FindDeltaAngleDegrees(Now.Yaw,Course.Yaw);
	I.Side = float(FMath::Clamp(Delta/35.,-1.,1.));
	I.Pitch = float(Course.Pitch-Now.Pitch)*FMath::Min(1.f,Dt*3);
	I.bFire = Way.Size()<128000 && FMath::Abs(Delta)<38;
	return I;
}
