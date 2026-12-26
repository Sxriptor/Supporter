#include "Ground/GroundModels.h"

#include "Shared/LowPoly.h"

namespace GroundModels
{
	static const FLinearColor RifleBlack(0.035f, 0.036f, 0.04f);
	static const FLinearColor RifleGrey(0.075f, 0.078f, 0.085f);
	static const FLinearColor RifleTan(0.23f, 0.17f, 0.10f);
	/** The same colours the squad wears. */
	static const FLinearColor Sleeve(0.04f, 0.13f, 0.14f);
	static const FLinearColor Cuff(0.03f, 0.10f, 0.12f);
	/** Noodle people are blue. */
	static const FLinearColor Skin(0.12f, 0.36f, 0.78f);

	UStaticMesh* Rifle()
	{
		return LowPoly::GetMesh(TEXT("Ground_Rifle"), [](FLowPoly& M)
		{
			// Body, stock, grip
			M.AddBox(FVector(6, 0, 1.5), FVector(26, 4.2, 6.5), RifleBlack);
			M.AddBox(FVector(8, 0, -2.6), FVector(10, 3.6, 3.5), RifleGrey);
			M.AddBar(FVector(-7, 0, 1.6), FVector(-20, 0, 1.6), 1.8, 1.8, RifleGrey);
			M.AddBox(FVector(-24, 0, -0.6), FVector(16, 3.6, 8), RifleTan);
			M.AddBox(FVector(-32.5, 0, -1.4), FVector(2, 4, 12), RifleBlack);
			M.AddBox(FVector(-4, 0, -6.5), FVector(4.6, 3.4, 10.5), RifleTan, FRotator(-18, 0, 0));
			M.AddBox(FVector(1.5, 0, -5.6), FVector(7, 1.2, 0.8), RifleGrey);
			// Around the barrel
			M.AddBox(FVector(32, 0, 1.2), FVector(27, 4.8, 5.6), RifleTan);
			for (int32 Slot = 0; Slot < 4; ++Slot)
			{
				M.AddBox(FVector(23 + Slot * 6, 0, 1.4), FVector(3.2, 5.1, 1.5), RifleBlack);
			}
			M.AddBar(FVector(45, 0, 1), FVector(63, 0, 1), 0.95, 0.85, RifleGrey);
			M.AddBar(FVector(62, 0, 1), FVector(68.5, 0, 1), 1.5, 1.4, RifleBlack);
			// Rail and the red dot: a frame one looks through
			M.AddBox(FVector(18, 0, 5), FVector(50, 2, 1), RifleBlack);
			M.AddBox(FVector(5, 0, 6.2), FVector(5, 2.6, 1.6), RifleGrey);
			// Chamfered reflex hood with an open optical axis at Z=10.
			for (double Side : {-1.,1.})
			{
				M.AddBox(FVector(5,Side*3.5,9.4), FVector(3.6,0.38,5.8), RifleBlack);
				M.AddBox(FVector(5,Side*3.03,12.65), FVector(3.6,0.4,1.6), RifleBlack, FRotator(0,0,Side*-45));
				M.AddBox(FVector(5,Side*3.2,7), FVector(6,1.2,1.8), RifleGrey);
				M.AddBar(FVector(4,Side*3.7,7), FVector(4,Side*4.2,7), .62,.62,RifleBlack);
			}
			M.AddBox(FVector(5,0,13.17), FVector(3.6,5.2,.4), RifleBlack);
			for (int32 Slot=0; Slot<15; ++Slot)
				M.AddBox(FVector(10+Slot*2,0,5.7), FVector(1.1,2.8,.5), RifleGrey);
			// Bolt handle and a lamp on the side
			M.AddBox(FVector(10, 2.8, 2.6), FVector(3, 1.6, 1.2), RifleGrey);
			M.AddBar(FVector(36, 3.6, 2.4), FVector(44, 3.6, 2.4), 1.2, 1.5, RifleBlack);
		});
	}

	UStaticMesh* Pistol()
	{
		return LowPoly::GetMesh(TEXT("Ground_Pistol"), [](FLowPoly& M)
		{
			M.AddBox(FVector(-3,0,-5), FVector(5,3.3,11), RifleBlack, FRotator(-12,0,0));
			M.AddBox(FVector(4,0,0), FVector(18,3.4,3), RifleBlack);
			M.AddBar(FVector(1,0,2.7), FVector(14,0,2.7), .9,.9,RifleBlack,14);
			M.AddBox(FVector(3,0,-4), FVector(7,1.6,.6), RifleBlack);
			M.AddBox(FVector(6,0,-2), FVector(.6,1.6,4), RifleBlack);
			M.AddBar(FVector(2,0,-1), FVector(1,0,-3), .4,.35,RifleGrey);
		});
	}

	UStaticMesh* PistolSlide()
	{
		return LowPoly::GetMesh(TEXT("Ground_PistolSlide"), [](FLowPoly& M)
		{
			M.AddBox(FVector(4,0,2.6), FVector(19,3.5,3.3), RifleGrey);
			M.AddBox(FVector(4,0.5,4.24), FVector(4,2,.15), RifleBlack);
			M.AddBox(FVector(-5.5,0,2.7), FVector(.15,2.7,2.5), RifleBlack);
			for (double Side : {-1.,1.})
			{
				for (int32 I=0; I<6; ++I)
					M.AddBox(FVector(-4.8+I*.6,Side*1.76,2.6), FVector(.26,.2,2.8), RifleBlack, FRotator(-12,0,0));
				M.AddBox(FVector(-4,Side*1.3,4.9), FVector(1.8,.9,1.5), RifleBlack);
				M.AddBox(FVector(-5,Side*1.3,5.1), FVector(.2,.35,.35), FLinearColor::White);
			}
			M.AddBox(FVector(12,0,4.8), FVector(1,.42,1.2), RifleBlack);
		});
	}

	UStaticMesh* PistolMagazine()
	{
		return LowPoly::GetMesh(TEXT("Ground_PistolMag"), [](FLowPoly& M)
		{
			M.AddBox(FVector(-3,0,-6), FVector(4,2.6,10), RifleGrey, FRotator(-12,0,0));
			M.AddBox(FVector(-4,0,-11), FVector(5,3.6,1), RifleGrey);
		});
	}

	UStaticMesh* Magazine()
	{
		return LowPoly::GetMesh(TEXT("Ground_Magazine"), [](FLowPoly& M)
		{
			M.AddBox(FVector(9, 0, -8), FVector(6.4, 2.6, 9), RifleGrey, FRotator(6, 0, 0));
			M.AddBox(FVector(10.4, 0, -15), FVector(6.4, 2.6, 8), RifleGrey, FRotator(15, 0, 0));
		});
	}

	UStaticMesh* LeftArm()
	{
		return LowPoly::GetMesh(TEXT("Ground_LeftArm"), [](FLowPoly& M)
		{
			M.AddEgg(FVector(30, -0.8, -3.6), FVector(5.6, 4.6, 3.2), Skin);
			for (int32 Finger = 0; Finger < 3; ++Finger)
			{
				M.AddEgg(FVector(27.5 + Finger * 3.4, -3.9, -0.6), FVector(1.9, 1.7, 3.2), Skin, FRotator::ZeroRotator, 10);
			}
			M.AddEgg(FVector(28, 3.6, -1.0), FVector(3.6, 1.7, 2.2), Skin, FRotator::ZeroRotator, 10);
			M.AddNoodle({FVector(29, -1.5, -5), FVector(19, -8, -13), FVector(4, -12, -24), FVector(-14, -21, -31)}, {2.9, 3.1, 3.4, 4.2}, Sleeve, 14);
			M.AddEgg(FVector(27, -3, -6.6), FVector(4.0, 4.0, 4.0), Cuff);
		});
	}

	UStaticMesh* RightArm()
	{
		return LowPoly::GetMesh(TEXT("Ground_RightArm"), [](FLowPoly& M)
		{
			M.AddEgg(FVector(-4.8, 0.6, -6.8), FVector(4.2, 3.9, 4.8), Skin, FRotator(-18, 0, 0));
			for (int32 Finger=0; Finger<3; ++Finger)
				M.AddEgg(FVector(-1.2,1.3,-5.5-Finger*1.7), FVector(2.2,1.9,1.05), Skin, FRotator(-8,0,0), 10);
			M.AddBox(FVector(-9,2,-11), FVector(4,8.2,2.4), RifleBlack, FRotator(-40,0,0));
			M.AddEgg(FVector(1.2, 1.9, -4), FVector(3.6, 1.4, 1.4), Skin, FRotator::ZeroRotator, 10);
			M.AddNoodle({FVector(-6, 1, -8.5), FVector(-14, 6, -16), FVector(-26, 9, -23), FVector(-42, 16, -31)}, {2.9, 3.1, 3.5, 4.4}, Sleeve, 14);
			M.AddEgg(FVector(-8.6, 2, -10.4), FVector(3.9), Cuff);
		});
	}

	UStaticMesh* Flash()
	{
		return LowPoly::GetMesh(TEXT("Ground_Flash"), [](FLowPoly& M)
		{
			M.AddBall(FVector::ZeroVector, FVector(50.0), FLinearColor(1.f, 0.72f, 0.35f, 0.f), 0.3, 11);
		});
	}

	UStaticMesh* Dust()
	{
		return LowPoly::GetMesh(TEXT("Ground_Dust"), [](FLowPoly& M)
		{
			M.AddBall(FVector::ZeroVector, FVector(50.0), FLinearColor(0.26f, 0.23f, 0.19f), 0.2, 5);
		});
	}

	UStaticMesh* Plane()
	{
		return LowPoly::GetMesh(TEXT("Ground_Gunship"), [](FLowPoly& M)
		{
			const FLinearColor Paint(0.05f, 0.055f, 0.06f), Dark(0.02f, 0.02f, 0.022f);
			M.AddBar(FVector(-500, 0, 0), FVector(1050, 0, 0), 215, 215, Paint, 8);
			M.AddBar(FVector(1050, 0, 0), FVector(1450, 0, -50), 215, 90, Paint, 8);
			M.AddBar(FVector(-500, 0, 0), FVector(-1500, 0, 160), 215, 50, Paint, 8);
			M.AddBox(FVector(250, 0, 200), FVector(430, 4000, 45), Paint);
			M.AddBox(FVector(-1370, 0, 230), FVector(280, 1500, 30), Paint);
			M.AddBox(FVector(-1370, 0, 560), FVector(330, 35, 720), Paint, FRotator(12, 0, 0));
			for (const double Side : {-1050.0, -520.0, 520.0, 1050.0})
			{
				M.AddBar(FVector(150, Side, 130), FVector(620, Side, 130), 60, 52, Dark);
				M.AddBar(FVector(625, Side, 130), FVector(635, Side, 130), 205, 205, Dark, 8);
			}
			// The guns stick out on the left
			for (const double Along : {700.0, -150.0, -330.0})
			{
				M.AddBar(FVector(Along, -180, -40), FVector(Along, -400, -90), 16, 12, Dark);
			}
		});
	}

	UStaticMesh* Prop(int32 Kind, FVector& OutHalf)
	{
		switch (Kind)
		{
		case 0:
			OutHalf = FVector(38, 135, 58);
			return LowPoly::GetMesh(TEXT("Ground_Sandbags"), [](FLowPoly& M)
			{
				FRandomStream Random(3);
				for (int32 Row = 0; Row < 4; ++Row)
				{
					const int32 Count = Row % 2 ? 4 : 5;
					for (int32 Bag = 0; Bag < Count; ++Bag)
					{
						const float Shade = Random.FRandRange(0.85f, 1.1f);
						M.AddBox(FVector(Random.FRandRange(-4.f, 4.f), (Bag - (Count - 1) * 0.5) * 55.0, 14.0 + Row * 28.0), FVector(66 - Row * 6, 53, 27),
							FLinearColor(0.36f * Shade, 0.29f * Shade, 0.18f * Shade), FRotator(0, Random.FRandRange(-5.f, 5.f), 0));
					}
				}
			});
		case 1:
			OutHalf = FVector(30, 150, 50);
			return LowPoly::GetMesh(TEXT("Ground_Barrier"), [](FLowPoly& M)
			{
				const FLinearColor Concrete(0.36f, 0.35f, 0.33f);
				M.AddBox(FVector(0, 0, 12), FVector(60, 300, 24), Concrete);
				M.AddBox(FVector(0, 0, 38), FVector(38, 300, 30), Concrete * 0.94f);
				M.AddBox(FVector(0, 0, 76), FVector(22, 300, 48), Concrete);
				M.AddBox(FVector(0, -75, 82), FVector(23, 50, 16), FLinearColor(0.5f, 0.09f, 0.04f));
				M.AddBox(FVector(0, 75, 82), FVector(23, 50, 16), FLinearColor(0.5f, 0.09f, 0.04f));
			});
		case 2:
			OutHalf = FVector(62, 105, 60);
			return LowPoly::GetMesh(TEXT("Ground_Crates"), [](FLowPoly& M)
			{
				const FLinearColor Wood(0.30f, 0.19f, 0.09f), Slat(0.21f, 0.13f, 0.06f), Green(0.08f, 0.12f, 0.05f);
				M.AddBox(FVector(0, -48, 45), FVector(92, 90, 90), Wood);
				M.AddBox(FVector(0, -48, 45), FVector(95, 12, 93), Slat);
				M.AddBox(FVector(0, -48, 45), FVector(94, 93, 10), Slat);
				M.AddBox(FVector(4, 53, 30), FVector(100, 84, 60), Green);
				M.AddBox(FVector(4, 53, 58), FVector(103, 87, 8), Green * 0.7f);
				M.AddBox(FVector(-6, 48, 85), FVector(64, 62, 48), Wood, FRotator(0, 17, 0));
			});
		default:
			OutHalf = FVector(56, 84, 48);
			return LowPoly::GetMesh(TEXT("Ground_Barrels"), [](FLowPoly& M)
			{
				const FLinearColor Colors[3] = {FLinearColor(0.09f, 0.16f, 0.24f), FLinearColor(0.32f, 0.10f, 0.05f), FLinearColor(0.13f, 0.15f, 0.08f)};
				const FVector Places[3] = {FVector(-22, -46, 0), FVector(-14, 40, 0), FVector(28, -4, 0)};
				for (int32 Index = 0; Index < 3; ++Index)
				{
					M.AddBar(Places[Index], Places[Index] + FVector(0, 0, 92), 29, 29, Colors[Index], 8);
					M.AddBar(Places[Index] + FVector(0, 0, 30), Places[Index] + FVector(0, 0, 34), 31, 31, Colors[Index] * 0.6f, 8);
					M.AddBar(Places[Index] + FVector(0, 0, 60), Places[Index] + FVector(0, 0, 64), 31, 31, Colors[Index] * 0.6f, 8);
				}
			});
		}
	}
}
