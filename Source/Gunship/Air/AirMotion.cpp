#include "Air/AirFlight.h"

#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void AAirFlight::IntegrateFlight(const FAirCommand& Input,float Dt,FRotator& R,FVector& At,APlaceBase* Place)
{
	// Mouse and guidance supply angles per frame. Keys supply continuous demands.
	FAirCommand I = Input;
	I.Turn /= Dt;
	I.Pitch /= Dt;
	I.Bank /= Dt;
	// The computer is kept off the ground, a player is not
	const bool bSoft = !IsHandFlown();
	const auto Height = [Place](const FVector& P) -> double
	{
		return Place ? Place->GroundZ(P.X,P.Y) : 0.;
	};
	double Floor = Height(At);
	for (double Left = Dt; Left>1.e-7;)
	{
		const double StepTime = FMath::Min(Left,1./120.);
		Left -= StepTime;
		Clearance = At.Z-Floor;
		if (bJet) FlyJet(I,float(StepTime),R,At);
		else if (bSoft) FlyRotor(I,float(StepTime),R,At);
		else FlyAcro(I,float(StepTime),R,At);
		At += Motion*StepTime;
		Floor = Height(At);
		const double Safe = Floor+(bJet ? 2500. : 900.);
		if (bSoft && At.Z<Safe)
		{
			At.Z = Safe;
			Motion.Z = FMath::Max(Motion.Z,0.);
		}
		if (At.Z>Floor+135000)
		{
			At.Z = Floor+135000;
			Motion.Z = FMath::Min(Motion.Z,0.);
		}
	}
	Clearance = At.Z-Floor;
}

void AAirFlight::FlyAcro(const FAirCommand& I,float Dt,FRotator& R,const FVector& At)
{
	// The lever stays where it was put
	Lever = FMath::Clamp(Lever+I.Lift*Dt*.5f,0.f,1.f);
	Collective = FMath::FInterpTo(Collective,Lever*2.,Dt,7.);

	// The stick asks for a turning speed. Let go and it stops turning, but stays tilted
	const double Grip = bLanded ? .15 : 1.;
	PitchRate = FMath::FInterpTo(PitchRate,FMath::Clamp(double(I.Pitch),-150.,150.)*Grip,Dt,9.);
	RollRate = FMath::FInterpTo(RollRate,FMath::Clamp(double(I.Bank),-190.,190.)*Grip,Dt,9.);
	const FVector Own = R.UnrotateVector(Motion);
	// The tail follows the wind a little, so a banked turn comes round
	const double Slip = bLanded ? 0. : FMath::RadiansToDegrees(FMath::Atan2(Own.Y,FMath::Max(FMath::Abs(Own.X),1500.)))*FMath::Clamp(Own.Size()/4000.,0.,1.)*.4;
	YawRate = FMath::FInterpTo(YawRate,FMath::Clamp(double(I.Turn),-100.,100.)*Grip+Slip,Dt,7.);
	// Around its own axes, so loops and rolls work
	const FQuat Turned = R.Quaternion()*FRotator(PitchRate*Dt,YawRate*Dt,RollRate*Dt).Quaternion();
	R = Turned.GetNormalized().Rotator();

	const FVector Disc = R.RotateVector(FVector::UpVector);
	const FVector Flat(Motion.X,Motion.Y,0);
	const double Speed = Motion.Size();
	// Clean air at speed and the cushion near the ground both help the rotor
	const double Help = 1.+.1*FMath::Clamp(Flat.Size()/3000.,0.,1.)+.08*FMath::Clamp((900.-Clearance)/700.,0.,1.);
	const double Inflow = Motion.Z*Disc.Z*.32;
	Motion += (Disc*(981.*Collective*Help-Inflow)-FVector(0,0,981)-Motion*(.05+Speed*.000013))*Dt;
	// Too far out the wind pushes it back. The attitude is the pilot's business
	const double Out = FMath::Clamp((At.Size2D()-139000.)/31000.,0.,1.);
	bReturning = Out>.1;
	Motion -= At.GetSafeNormal2D()*(Out*1500.*Dt);
}

bool AAirFlight::Touch(const FVector& Old,FVector& At,FRotator& R,float Dt,UGunshipHub& H)
{
	const double Size = bJet ? 140. : 165.;
	FCollisionQueryParams Query(TEXT("AirTouch"),false,this);
	FHitResult Hit;
	const FCollisionShape Ball = FCollisionShape::MakeSphere(float(Size));
	bool bHit = false;
	for (int32 Try=0; Try<4; ++Try)
	{
		bHit = GetWorld()->SweepSingleByChannel(Hit,Old,At,FQuat::Identity,ECC_Visibility,Ball,Query);
		// People and cars do not stop a helicopter
		if (!bHit || !Hit.GetActor() || !Hit.GetActor()->IsA<AUnitBase>()) break;
		Query.AddIgnoredActor(Hit.GetActor());
		bHit = false;
	}
	FVector Normal = Hit.ImpactNormal;
	FVector Stop = Hit.Location;
	if (bHit && Hit.bStartPenetrating)
	{
		Normal = Hit.Normal;
		Stop = Old+Normal*(Hit.PenetrationDepth+1.);
	}
	const double Floor = (H.Place ? H.Place->GroundZ(At.X,At.Y) : 0.)+Size;
	if (!bHit && At.Z<=Floor)
	{
		bHit = true;
		Normal = FVector::UpVector;
		Stop = FVector(At.X,At.Y,Floor);
	}
	// It rocks on the skids a little without having left the ground
	SkidTime -= Dt;
	bLanded = SkidTime>0;
	if (!bHit) return false;
	const TCHAR* Into = Cast<AAirFlight>(Hit.GetActor()) ? TEXT("another aircraft") : Normal.Z>.7 ? TEXT("the ground") : TEXT("a building");
	const double Into01 = FMath::Max(0.,-FVector::DotProduct(Motion,Normal));
	const double Upright = R.RotateVector(FVector::UpVector).Z;
	const bool bFlat = Normal.Z>.7;
	const double Along = FVector::VectorPlaneProject(Motion,Normal).Size();
	// Before the fight it cannot break
	const bool bCounts = H.Phase==EMissionPhase::Playing;
	const bool bGentle = bFlat ? Into01<900 && Upright>.8 && Along<1800 : Into01<300;
	if (bCounts && (bJet || !bGentle))
	{
		At = Stop;
		Crash(1.f,Into);
		return true;
	}
	if (bCounts && bFlat && Into01>400) Crash(float((Into01-400)/500*.8),Into);
	At = Stop+Normal*(bFlat ? .2 : 1.5);
	if (!bFlat) Motion += Normal*Into01;
	if (bFlat)
	{
		bLanded = true;
		// On the skids: they grip, and they hold it level
		SkidTime = .3f;
		Motion.Z = FMath::Max(Motion.Z,0.);
		Motion = Motion.Size2D()<120 ? FVector(0,0,Motion.Z) : FMath::VInterpTo(Motion,FVector(0,0,Motion.Z),Dt,3.);
		if (Lever<.55f)
		{
			R.Pitch = FMath::FInterpTo(R.Pitch,0.,Dt,5.);
			R.Roll = FMath::FInterpTo(R.Roll,0.,Dt,5.);
		}
	}
	return false;
}

void AAirFlight::Crash(float Damage,const TCHAR* Into)
{
	UE_LOG(LogGunship,Log,TEXT("Air touched %s, damage %.2f, %.0f m/s"),Into,Damage,Motion.Size()*.01);
	bWrecked = bWrecked || Damage>=1;
	if (bWrecked)
	{
		Motion = FVector::ZeroVector;
		// Watch it burn from behind
		bOutside = true;
		Camera();
	}
	if (HasAuthority())
	{
		Pending += Damage*260;
		bCrashed = bCrashed || Damage>=1;
	}
	else ServerCrash(Damage);
}

void AAirFlight::ServerCrash_Implementation(float Damage)
{
	if (!IsForGuest() || !FMath::IsFinite(Damage) || Damage<=0) return;
	Pending += FMath::Min(Damage,1.f)*260;
	bCrashed = bCrashed || Damage>=1;
}

FAirCommand AAirFlight::TestFlight(float Dt)
{
	FAirCommand I;
	const float T = TestTime;
	TestTime += Dt;
	static const bool bLand = FParse::Param(FCommandLine::Get(),TEXT("AirTestLand"));
	if (bLand)
	{
		// Down on the skids with the lever alone, rest there, and up again
		TestRest += bLanded ? Dt : 0;
		const double Want = TestRest>4 ? 600. : -FMath::Clamp((Clearance-165)*.3,150.,1200.);
		I.Lift = float(FMath::Clamp((Want-Motion.Z)*.004-(Lever-.5)*2.,-1.,1.));
	}
	// Roll over, let go, roll back, climb, land on the lever, then lift and dive into the ground
	else if (T>3 && T<4) I.Bank = 40*Dt;
	else if (T>7 && T<8) I.Bank = -40*Dt;
	else if (T>10 && T<11) I.Lift = .4f;
	else if (T>13 && T<14) I.Lift = -.4f;
	else if (T>16 && T<18) I.Bank = 180*Dt;
	else if (T>21 && T<22.5f) I.Pitch = -40*Dt;
	const int32 Now = int32(TestTime);
	if (Now!=int32(T)) UE_LOG(LogGunship,Log,TEXT("Air test %d s: pitch %.0f roll %.0f yaw %.0f, lever %.2f, height %.0f m, speed %.0f m/s, climb %.1f m/s, landed %d"),
		Now,GetActorRotation().Pitch,GetActorRotation().Roll,GetActorRotation().Yaw,Lever,Clearance*.01,Motion.Size()*.01,Motion.Z*.01,bLanded);
	return I;
}

void AAirFlight::FlyRotor(const FAirCommand& I,float Dt,FRotator& R,const FVector& At)
{
	const bool AutoPilot = bBot || !GetController();
	const FRotator Heading(0,R.Yaw,0);
	const FVector Local = Heading.UnrotateVector(Motion);
	const double Edge = FMath::Clamp((At.Size2D()-139000)/31000,0.,1.);
	bReturning = Edge>.1;
	const FVector Home = Heading.UnrotateVector(-At.GetSafeNormal2D());
	if (!AutoPilot)
	{
		RotorTrim = FMath::Clamp(RotorTrim+I.Pitch*Dt,-38.,29.);
		if (!I.Pitch && !I.bFire && !I.bRocket)
			RotorTrim = FMath::FInterpTo(RotorTrim,0.,Dt,1.55);
	}
	// Cyclic tilts the rotor. Releasing it levels the disc before drag bleeds off drift.
	double Pitch = RotorTrim-32*I.Forward;
	double Bank = I.Side*36.;
	if (AutoPilot)
	{
		Pitch = (Local.X-I.Forward*4900)*.014;
		Bank = -Local.Y*.014;
	}
	Pitch = FMath::Lerp(Pitch,(Local.X-Home.X*4500)*.014,Edge);
	Bank = FMath::Lerp(Bank,(Home.Y*4500-Local.Y)*.014,Edge);
	PitchRate += ((FMath::Clamp(Pitch,-43.,34.)-R.Pitch)*32-9*PitchRate)*Dt;
	RollRate += ((FMath::Clamp(Bank,-42.,42.)-R.Roll)*36-10*RollRate)*Dt;
	R.Pitch += PitchRate*Dt;
	R.Roll += RollRate*Dt;
	const double Coordination = FMath::Clamp(Local.X/3700.,0.,1.)*R.Roll*.45;
	YawRate = FMath::FInterpTo(YawRate,FMath::Clamp(double(I.Turn)+Coordination,-78.,78.),Dt,5.);
	R.Yaw += YawRate*Dt;

	const FVector Disc = R.RotateVector(FVector::UpVector);
	const double SinkGuard = FMath::Clamp((2600-Clearance)/1600.,0.,1.);
	const double Climb = FMath::Max(I.Lift*1300.,-1300.*(1-SinkGuard));
	const double Demand = (981.+(Climb-Motion.Z)*1.45)/(981.*FMath::Max(.55,Disc.Z));
	Collective = FMath::FInterpTo(Collective,FMath::Clamp(Demand,.3,1.85),Dt,5.);
	const FVector Horizontal(Motion.X,Motion.Y,0);
	const double Drag = .055 + Horizontal.Size()*.000014;
	Motion += (Disc*(981.*Collective)-FVector(0,0,981)-Horizontal*Drag)*Dt;
}
