#pragma once

#include "CoreMinimal.h"

/** Everything that is needed to make a town out of an address. */
struct FPlaceOrder
{
	double Lat = 0.0;
	double Lon = 0.0;
	/** Town and country. Never the street: friends see it. */
	FString Name;
	/** What Overpass answered to GetQuery. */
	FString Map;
	/** Terrarium tiles by zoom, x, y: the PNG files. */
	TMap<FIntVector, TArray<uint8>> Tiles;
};

struct FPlaceAnswer
{
	/** Why there is no place. Empty if there is one. */
	FString Problem;
	/** The same as Content/Places/<id>.json. */
	FString Json;
	FString Biome;
	int32 Houses = 0;
	/** Of these made up, because the map has roads but hardly any houses here. */
	int32 Invented = 0;
	int32 Roads = 0;
	int32 Trees = 0;
};

/** What Tools/Places/fetch_place.js does, for the player's own address. Plain data, on any thread. */
namespace PlaceMaker
{
	/** What to ask Overpass. */
	FString GetQuery(double Lat, double Lon);
	/** Which elevation tiles are needed. */
	TArray<FIntVector> GetTiles(double Lat, double Lon);
	FPlaceAnswer Make(const FPlaceOrder& Order);
}
