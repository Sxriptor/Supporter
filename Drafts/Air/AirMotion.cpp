#include "Air/AirFlight.h"

void AAirFlight::IntegrateFlight(const FAirCommand& Input,float Dt,FRotator& R,FVector& At,APlaceBase* Place)
{
	// Mouse and guidance supply angles per frame. Keys supply continuous demands.
	FAirCommand I = Input;
	I.Turn /= Dt;
	I.Pitch /= Dt;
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
		else FlyRotor(I,float(StepTime),R,At);
		At += Motion*StepTime;
		Floor = Height(At);
		const double Safe = Floor+(bJet ? 2500. : 900.);
		if (At.Z<Safe)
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
