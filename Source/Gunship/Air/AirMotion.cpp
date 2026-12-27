#include "Air/AirFlight.h"

#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Gunship.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void AAirFlight::IntegrateFlight(const FAirCommand& Input,float Dt,FRotator& R,FVector& At,APlaceBase* Place)
{
	// Mouse and guidance supply angles per frame. Keys supply continuous demands.
	if (Dt <= UE_SMALL_NUMBER) return;
	FAirCommand I = Input;
	const bool bStick = bJet && IsHandFlown();
	// The stick of a jet is a position, not an angle
	if (!bStick)
	{
		I.Turn /= Dt;
		I.Pitch /= Dt;
		I.Bank /= Dt;
	}
	// The computer is kept off the ground, a player is not
	const bool bSoft = !IsHandFlown();
	const auto Height = [Place](const FVector& P) -> double
	{
		double Z;
		if (Place && Place->WaterSurface(P,Z)) return Z;
		return Place ? Place->GroundZ(P.X,P.Y) : 0.;
	};
	double Floor = Height(At);
	for (double Left = Dt; Left>1.e-7;)
	{
		const double StepTime = FMath::Min(Left,1./120.);
		Left -= StepTime;
		Clearance = At.Z-Floor;
		if (bStick) FlyStick(I,float(StepTime),R,At);
		else if (bJet) FlyJet(I,float(StepTime),R,At);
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
		const double Roof = Floor+(bStick ? 400000. : bSoft ? 135000. : 250000.);
		if (At.Z>Roof)
		{
			At.Z = Roof;
			Motion.Z = FMath::Min(Motion.Z,0.);
		}
	}
	Clearance = At.Z-Floor;
}

void AAirFlight::FlyAcro(const FAirCommand& I,float Dt,FRotator& R,const FVector& At)
{
	// The lever stays where it was put
	Lever = FMath::Clamp(Lever+I.Lift*Dt*.5f,0.f,1.f);

	// Every degree the hand asks for is flown, also after a fast swipe: what the machine cannot do yet is owed
	Owed.X = FMath::Clamp(Owed.X+I.Pitch*Dt,-60.,60.);
	Owed.Y = FMath::Clamp(Owed.Y+I.Bank*Dt,-80.,80.);
	const FVector Own = R.UnrotateVector(Motion);
	double Power = Lever*2.;
	if (bHover)
	{
		// Holds the place and the height until the pilot takes over
		const FVector Ahead = FRotator(0,R.Yaw,0).UnrotateVector(Motion);
		const double WantPitch = FMath::Clamp(Ahead.X*.03,-20.,20.);
		const double WantRoll = FMath::Clamp(-Ahead.Y*.03,-20.,20.);
		Owed.X = FMath::Clamp((WantPitch-R.Pitch)*.35,-14.,14.);
		Owed.Y = FMath::Clamp(FMath::FindDeltaAngleDegrees(R.Roll,WantRoll)*.35,-18.,18.);
		const double Up = R.RotateVector(FVector::UpVector).Z;
		Power = FMath::Clamp((1.+(I.Lift*700.-Motion.Z)*.0022)/FMath::Max(Up,.4),0.,1.95);
		Lever = float(Power*.5);
	}
	Collective = FMath::FInterpTo(Collective,Power,Dt,7.);

	const double Grip = bLanded ? .15 : 1.;
	PitchRate = FMath::FInterpTo(PitchRate,FMath::Clamp(Owed.X*12.,-150.,150.)*Grip,Dt,22.);
	RollRate = FMath::FInterpTo(RollRate,FMath::Clamp(Owed.Y*12.,-260.,260.)*Grip,Dt,22.);
	Owed.X -= PitchRate*Dt;
	Owed.Y -= RollRate*Dt;
	if (bLanded) Owed *= FMath::Exp(-6.*Dt);

	// The tail follows the wind, so a banked turn comes round by itself. In a hover it does nothing
	const double Wind = FMath::Clamp((Own.Size()-600.)/3200.,0.,1.);
	const double Slip = bLanded ? 0. : FMath::RadiansToDegrees(FMath::Atan2(Own.Y,FMath::Max(FMath::Abs(Own.X),1500.)))*Wind;
	YawRate = FMath::FInterpTo(YawRate,FMath::Clamp(double(I.Turn),-100.,100.)*Grip,Dt,6.);
	// Around its own axes, so loops and rolls work
	FQuat Turned = R.Quaternion()*FRotator(PitchRate*Dt,YawRate*Dt,RollRate*Dt).Quaternion();
	// The turn from the bank goes around the vertical: the nose stays as high as the pilot put it
	const double Tilt = FMath::RadiansToDegrees(FMath::Atan2(Turned.GetRightVector().Z,Turned.GetUpVector().Z));
	const double Level = FMath::Clamp((95.-FMath::Abs(Tilt))/25.,0.,1.);
	const double Bend = bLanded ? 0. : -FMath::RadiansToDegrees(981.*FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Tilt,-62.,62.)))/FMath::Max(Own.Size(),1800.))*Wind;
	Bended = FMath::FInterpTo(Bended,FMath::Clamp(Bend+Slip*.8,-75.,75.)*Level,Dt,5.);
	Turned = FQuat(FVector::UpVector,FMath::DegreesToRadians(Bended*Dt))*Turned;
	R = Turned.GetNormalized().Rotator();

	const FVector Disc = R.RotateVector(FVector::UpVector);
	const FVector Flat(Motion.X,Motion.Y,0);
	const double Speed = Motion.Size();
	// Clean air at speed and the cushion near the ground both help the rotor
	const double Help = 1.+.1*FMath::Clamp(Flat.Size()/3000.,0.,1.)+.08*FMath::Clamp((900.-Clearance)/700.,0.,1.);
	const double Inflow = Motion.Z*Disc.Z*.32;
	// The side of the hull is a barn door: it carves through a turn instead of sliding on
	const FVector Side = R.RotateVector(FVector::RightVector)*(Own.Y*.55*Wind);
	Motion += (Disc*(981.*Collective*Help-Inflow)-FVector(0,0,981)-Motion*(.04+Speed*.0000105)-Side)*Dt;
	GForce = Collective*Help;
	// Too far out the wind pushes it back. The attitude is the pilot's business
	const double Out = FMath::Clamp((At.Size2D()-220000.)/60000.,0.,1.);
	bReturning = At.Size2D()>190000.;
	Motion -= At.GetSafeNormal2D()*(Out*1500.*Dt);
}

void AAirFlight::FlyStick(const FAirCommand& I,float Dt,FRotator& R,const FVector& At)
{
	// Throttle stays where it is put. Pulled back beyond idle it opens the air brake
	Throttle = FMath::Clamp(Throttle+I.Forward*Dt*.6f,0.f,1.f);
	AirBrake = FMath::FInterpTo(AirBrake,I.Forward<0 && Throttle<=0 ? 1.f : 0.f,Dt,5.f);
	EnginePower = FMath::FInterpTo(EnginePower,I.bBoost ? 1.65 : double(Throttle),Dt,I.bBoost ? 3.5 : 2.2);

	const double Speed = FMath::Max(Motion.Size(),1.);
	const FVector Way = Motion/Speed;
	// How well the air holds the wings and the rudders. Below about 45 m/s there is nothing
	const double Bite = FMath::Clamp((Speed-2500.)/7000.,.12,1.);
	const double Hold = FMath::Clamp((Speed-4000.)/2200.,0.,1.);
	bStalled = Hold<.55;

	// The wing: the slower, the less it can pull
	const double Most = FMath::Clamp(FMath::Square(Speed/4800.),.3,11.);
	const double PerG = FMath::RadiansToDegrees(981./FMath::Max(Speed,3000.));
	const double Pull = I.Pitch>=0 ? I.Pitch*FMath::Min(PerG*Most,80.) : I.Pitch*FMath::Min(PerG*FMath::Min(Most,5.),45.);
	PitchRate = FMath::FInterpTo(PitchRate,Pull,Dt,7.);
	RollRate = FMath::FInterpTo(RollRate,I.Bank*250.*Bite,Dt,9.);

	// Nose and way want to be the same: the fin does it at once, the wing by lifting
	FVector Own = R.UnrotateVector(Motion);
	const double Ahead = FMath::Max(FMath::Abs(Own.X),1500.);
	const double Beta = FMath::RadiansToDegrees(FMath::Atan2(Own.Y,Ahead));
	const double Alpha = FMath::RadiansToDegrees(FMath::Atan2(-Own.Z,Ahead));
	YawRate = FMath::FInterpTo(YawRate,I.Turn*22.*Bite+FMath::Clamp(Beta,-40.,40.)*.8,Dt,5.);
	// Without air under the wings the nose falls to where it is going, and flies again
	const double Drop = -FMath::Clamp(Alpha,-60.,60.)*1.4*(1.-Hold);
	FQuat Q = R.Quaternion()*FRotator((PitchRate+Drop)*Dt,YawRate*Dt,RollRate*Dt).Quaternion();

	// A bank alone already turns it, like a plane that is trimmed. Pulling comes on top of that
	const FVector Top = Q.GetUpVector(), Nose = Q.GetForwardVector();
	const double Tilt = FMath::RadiansToDegrees(FMath::Atan2(Q.GetRightVector().Z,Top.Z));
	const double Trim = FMath::Clamp((80.-FMath::Abs(Tilt))/25.,0.,1.)*FMath::Clamp((70.-FMath::Abs(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Nose.Z,-1.,1.)))))/20.,0.,1.)*Hold;
	const double Round = -981.*FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Tilt,-68.,68.)))/FMath::Max(Speed,5000.)*Trim;
	const FQuat Curve(FVector::UpVector,Round*Dt);
	Q = Curve*Q;
	Motion = Curve.RotateVector(Motion);

	// Lift bends the way, it does not make speed
	Own = Q.UnrotateVector(Motion);
	const double Lift = FMath::Clamp(-Own.Z*6.*Bite,-Most*981.*1.25,Most*981.*1.25)*Hold;
	Own.Z += Lift*Dt;
	Own.Y -= Own.Y*2.6*Bite*Hold*Dt;
	Motion = Q.RotateVector(Own).GetSafeNormal()*Speed;

	GForce = Lift/981.+Top.Z*Trim;
	const double Drag = Speed*Speed*(.00000207+.0000052*AirBrake)+18.*GForce*GForce+260.*AirBrake;
	const double Thrust = 90.+940.*FMath::Min(EnginePower,1.)+2050.*FMath::Max(EnginePower-1.,0.);
	// Trimmed: the wings carry it as long as they are more or less level
	FVector Fall(0,0,-981.);
	Fall -= (Fall-Way*FVector::DotProduct(Fall,Way))*Trim;
	Motion += (Q.GetForwardVector()*Thrust-Way*Drag+Fall)*Dt;

	// Far outside the town it comes round by itself. Nobody hits a wall
	const double Far = At.Size2D();
	bReturning = Far>270000.;
	const double Home = FMath::Clamp((Far-300000.)/40000.,0.,1.);
	if (Home>0)
	{
		const double Off = FMath::FindDeltaAngleDegrees(Motion.Rotation().Yaw,(-At).Rotation().Yaw);
		const FQuat Back(FVector::UpVector,FMath::DegreesToRadians(FMath::Clamp(Off,-40.,40.)*Home)*Dt);
		Q = Back*Q;
		Motion = Back.RotateVector(Motion);
	}
	R = Q.GetNormalized().Rotator();
	Airspeed = Motion.Size();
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
	double Surface = 0.;
	const bool bWet = H.Place && H.Place->WaterSurface(At,Surface);
	const double Floor = (bWet ? Surface : H.Place ? H.Place->GroundZ(At.X,At.Y) : 0.)+Size;
	if (bWet && At.Z <= Floor && H.Phase == EMissionPhase::Playing && (!bHit || Stop.Z <= Floor))
	{
		At.Z = Floor;
		Crash(1.f,TEXT("water"));
		return true;
	}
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
	if (bJet)
	{
		// While they still listen to the briefing: once more from above
		At.Z += 40000.;
		R = FRotator(0,R.Yaw,0);
		Motion = R.Vector()*16000.;
		return false;
	}
	if (!bFlat) Motion += Normal*Into01;
	if (bFlat)
	{
		bLanded = true;
		// On the skids: they grip, and they hold it level
		SkidTime = .3f;
		Motion.Z = FMath::Max(Motion.Z,0.);
		const double Grip = Motion.Size2D()<120 ? 0. : FMath::Exp(-3.*Dt);
		Motion.X *= Grip;
		Motion.Y *= Grip;
		if (Lever<.55f)
		{
			const double Settle = FMath::Exp(-5.*Dt);
			R.Pitch *= Settle;
			R.Roll *= Settle;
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
	const int32 Now = int32(TestTime);
	const FRotator Turn = GetActorRotation();
	const auto At = [T,this](float When) { return T<When && TestTime>=When; };
	static const bool bLand = FParse::Param(FCommandLine::Get(),TEXT("AirTestLand"));
	if (bJet)
	{
		// Everything a jet should do: level, roll, loop, hard turn, hands off in a bank, stall and out of it
		const auto Level = [&I,&Turn]()
		{
			I.Bank = float(FMath::Clamp(-Turn.Roll*.02,-.6,.6));
			I.Pitch = float(FMath::Clamp((5.-Turn.Pitch)*.03,-.4,.4));
		};
		if (T<4) Level();
		else if (T<5.7f) I.Bank = 1;
		else if (T<9) Level();
		else if (T<23) { I.Pitch = 1; I.bBoost = true; }
		else if (T<28) Level();
		else if (T<36) { I.Bank = float(FMath::Clamp((78.-Turn.Roll)*.04,-1.,1.)); I.Pitch = .85f; I.Forward = 1; }
		else if (T<40) Level();
		else if (T<41) I.Bank = float(FMath::Clamp((45.-Turn.Roll)*.06,-1.,1.));
		else if (T<48) {}
		else if (T<52) Level();
		else if (T<66) { I.Forward = -1; I.Pitch = float(FMath::Clamp((30.-Turn.Pitch)*.05,-1.,1.)); I.Bank = float(FMath::Clamp(-Turn.Roll*.02,-.6,.6)); }
		else { Level(); I.bBoost = true; }
		I.bView = At(30) || At(38) || At(72);
		Stick = FVector2D(I.Bank,I.Pitch);
	}
	else if (bLand)
	{
		// Down on the skids with the lever alone, rest there, and up again
		TestRest += bLanded ? Dt : 0;
		const double Want = TestRest>4 ? 600. : -FMath::Clamp((Clearance-165)*.3,150.,1200.);
		I.Lift = float(FMath::Clamp((Want-Motion.Z)*.004-(Lever-.5)*2.,-1.,1.));
	}
	else
	{
		// Forward, a banked turn, stop with the hover hold, a swipe that rolls it over, and the hold again
		if (T>3 && T<4) I.Pitch = -25*Dt;
		else if (T>10 && T<11) I.Bank = 40*Dt;
		else if (T>20 && T<21) I.Bank = -40*Dt;
		if (At(24)) bHover = true;
		if (At(38)) bHover = false;
		if (T>40 && T<41.7f) I.Bank = 211*Dt;
		if (At(44)) bHover = true;
		I.bView = At(16) || At(30) || At(39);
	}
	if (Now!=int32(T)) UE_LOG(LogGunship,Log,TEXT("Air test %d s: pitch %.0f roll %.0f yaw %.0f, lever %.2f, height %.0f m, speed %.0f m/s, climb %.1f m/s, load %.1f g, landed %d stalled %d hover %d"),
		Now,Turn.Pitch,Turn.Roll,Turn.Yaw,bJet ? Throttle : Lever,Clearance*.01,Motion.Size()*.01,Motion.Z*.01,GForce,bLanded,bStalled,bHover);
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

void AAirFlight::HandTest(APlayerController& P,float Dt)
{
	const float T = TestTime;
	TestTime += Dt;
	struct FMove { float From, To, X, Y; };
	struct FPress { float From, To; FKey Key; };
	// Mouse counts a second: 1000 is about 3 cm with an ordinary mouse
	static const TArray<FMove> JetMoves = {{3,3.4f,1200,0},{7,7.4f,-1200,0},{11,14,0,500},{30,30.5f,1000,0},{31,36,60,700}};
	static const TArray<FPress> JetKeys = {{17,18,EKeys::D},{20,26,EKeys::SpaceBar},{20,26,EKeys::LeftShift},{38,39,EKeys::A},{41,43,EKeys::S},{44,46,EKeys::E}};
	static const TArray<FMove> HeliMoves = {{3,3.5f,0,-800},{7,7.5f,900,0},{14,14.5f,-900,0},{26,26.6f,3000,0}};
	static const TArray<FPress> HeliKeys = {{18,18.1f,EKeys::X},{29,29.1f,EKeys::X},{35,36,EKeys::LeftShift},{38,39,EKeys::SpaceBar},{41,42,EKeys::D},{44,44.5f,EKeys::W}};
	const auto Send = [&P](const FKey& Key,EInputEvent Event) { P.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,Event,Event==IE_Pressed ? 1.f : 0.f,false,0)); };
	for (const FMove& M : bJet ? JetMoves : HeliMoves)
	{
		const float Part = FMath::Max(0.f,FMath::Min(TestTime,M.To)-FMath::Max(T,M.From));
		if (Part<=0) continue;
		if (M.X) P.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),EKeys::MouseX,M.X*Part,Dt,1,0));
		if (M.Y) P.InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),EKeys::MouseY,M.Y*Part,Dt,1,0));
	}
	for (const FPress& K : bJet ? JetKeys : HeliKeys)
	{
		if (T<K.From && TestTime>=K.From) Send(K.Key,IE_Pressed);
		if (T<K.To && TestTime>=K.To) Send(K.Key,IE_Released);
	}
	const FRotator Turn = GetActorRotation();
	if (int32(TestTime*2)!=int32(T*2)) UE_LOG(LogGunship,Log,TEXT("Hand %.1f s: pitch %.0f roll %.0f yaw %.0f, stick %.2f %.2f, lever %.2f, height %.0f m, speed %.0f m/s, load %.1f g, hover %d"),
		int32(TestTime*2)*.5f,Turn.Pitch,Turn.Roll,Turn.Yaw,Stick.X,Stick.Y,bJet ? Throttle : Lever,Clearance*.01,Motion.Size()*.01,GForce,bHover);
}
