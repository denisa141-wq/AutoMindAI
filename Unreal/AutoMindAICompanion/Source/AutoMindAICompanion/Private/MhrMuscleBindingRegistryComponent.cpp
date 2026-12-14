#include "MhrMuscleBindingRegistryComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    constexpr int32 ExpectedBoneCount = 126;
    constexpr int32 ExpectedMuscleCount = 26;
    constexpr int32 ExpectedSchemaVersion = 2;

    bool ReadObject(const FString& Path, TSharedPtr<FJsonObject>& OutObject, FString& OutError)
    {
        FString Text;
        if (!FFileHelper::LoadFileToString(Text, *Path))
        {
            OutError = FString::Printf(TEXT("Cannot read JSON file: %s"), *Path);
            return false;
        }
        const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
        if (!FJsonSerializer::Deserialize(Reader, OutObject) || !OutObject.IsValid())
        {
            OutError = FString::Printf(TEXT("Invalid JSON file: %s"), *Path);
            return false;
        }
        return true;
    }

    bool RequiredString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FString& Out)
    {
        return Object.IsValid() && Object->TryGetStringField(Field, Out) &&
            !Out.TrimStartAndEnd().IsEmpty();
    }

    FString ResolvePath(const FString& Path)
    {
        return FPaths::IsRelative(Path)
            ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Path)
            : FPaths::ConvertRelativePathToFull(Path);
    }
}

UMhrMuscleBindingRegistryComponent::UMhrMuscleBindingRegistryComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

bool UMhrMuscleBindingRegistryComponent::LoadRegistry()
{
    // Fail closed: never leave stale records visible after a failed reload.
    bRegistryValid = false;
    Bindings.Reset();
    ValidationErrors.Reset();

    if (!TargetMesh || !TargetMesh->GetSkeletalMeshAsset())
    {
        ValidationErrors.Add(TEXT("A target SkeletalMeshComponent with an assigned mesh is required."));
        return false;
    }

    TSharedPtr<FJsonObject> Catalog;
    TSharedPtr<FJsonObject> Registry;
    FString Error;
    const FString CatalogPath = ResolvePath(BoneCatalogFilePath);
    const FString RegistryPath = ResolvePath(MuscleRegistryFilePath);
    if (!ReadObject(CatalogPath, Catalog, Error) || !ReadObject(RegistryPath, Registry, Error))
    {
        ValidationErrors.Add(Error);
        return false;
    }

    double Number = 0.0;
    const TArray<TSharedPtr<FJsonValue>>* BoneValues = nullptr;
    if (!Catalog->TryGetNumberField(TEXT("expected_bone_count"), Number) ||
        Number != static_cast<double>(ExpectedBoneCount) ||
        !Catalog->TryGetArrayField(TEXT("bones"), BoneValues) ||
        !BoneValues || BoneValues->Num() != ExpectedBoneCount)
    {
        ValidationErrors.Add(TEXT("Canonical bone catalog must declare and contain exactly 126 bones."));
        return false;
    }

    // FString sets enforce exact, case-sensitive canonical-name matching.
    TSet<FString> CanonicalNames;
    for (const TSharedPtr<FJsonValue>& Value : *BoneValues)
    {
        const TSharedPtr<FJsonObject> Bone = Value.IsValid() ? Value->AsObject() : nullptr;
        FString Name;
        if (!RequiredString(Bone, TEXT("name"), Name) || CanonicalNames.Contains(Name))
        {
            ValidationErrors.Add(TEXT("Canonical bone catalog contains an empty or duplicate name."));
            return false;
        }
        CanonicalNames.Add(Name);
    }

    const FReferenceSkeleton& RefSkeleton = TargetMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
    if (RefSkeleton.GetRawBoneNum() != ExpectedBoneCount)
    {
        ValidationErrors.Add(FString::Printf(
            TEXT("Target mesh has %d raw bones; expected exactly 126."),
            RefSkeleton.GetRawBoneNum()));
        return false;
    }

    TSet<FString> MeshNames;
    for (int32 Index = 0; Index < RefSkeleton.GetRawBoneNum(); ++Index)
    {
        MeshNames.Add(RefSkeleton.GetBoneName(Index).ToString());
    }
    if (MeshNames.Num() != ExpectedBoneCount || MeshNames.Num() != CanonicalNames.Num())
    {
        ValidationErrors.Add(TEXT("Target mesh contains duplicate or unexpected bone names."));
        return false;
    }
    for (const FString& Name : CanonicalNames)
    {
        if (!MeshNames.Contains(Name))
        {
            ValidationErrors.Add(FString::Printf(TEXT("Target mesh is missing canonical bone '%s'."), *Name));
            return false;
        }
    }

    FString Rig;
    FString Status;
    if (!RequiredString(Registry, TEXT("rig"), Rig) || Rig != TEXT("Meta MHR v1.0.1 LOD0") ||
        !RequiredString(Registry, TEXT("status"), Status) || Status != TEXT("COARSE_SEGMENT_PROXY_ONLY") ||
        !Registry->TryGetNumberField(TEXT("schema_version"), Number) ||
        Number != static_cast<double>(ExpectedSchemaVersion) ||
        !Registry->TryGetNumberField(TEXT("expected_bone_count"), Number) ||
        Number != static_cast<double>(ExpectedBoneCount) ||
        !Registry->TryGetNumberField(TEXT("entry_count"), Number) ||
        Number != static_cast<double>(ExpectedMuscleCount))
    {
        ValidationErrors.Add(TEXT("Muscle registry metadata does not match schema v2 / MHR-126 / 26 entries."));
        return false;
    }

    const TArray<TSharedPtr<FJsonValue>>* MuscleValues = nullptr;
    if (!Registry->TryGetArrayField(TEXT("muscles"), MuscleValues) ||
        !MuscleValues || MuscleValues->Num() != ExpectedMuscleCount)
    {
        ValidationErrors.Add(TEXT("Muscle registry must contain exactly 26 entries."));
        return false;
    }

    TArray<FMhrMuscleSegmentBinding> Candidate;
    Candidate.Reserve(ExpectedMuscleCount);
    TSet<FString> UniqueIds;

    for (const TSharedPtr<FJsonValue>& Value : *MuscleValues)
    {
        const TSharedPtr<FJsonObject> Muscle = Value.IsValid() ? Value->AsObject() : nullptr;
        FString Id, DisplayName, Side, MappingKind, LandmarkStatus;
        const TArray<TSharedPtr<FJsonValue>>* Segments = nullptr;
        if (!RequiredString(Muscle, TEXT("id"), Id) ||
            !RequiredString(Muscle, TEXT("display_name"), DisplayName) ||
            !RequiredString(Muscle, TEXT("side"), Side) ||
            !RequiredString(Muscle, TEXT("mapping_kind"), MappingKind) ||
            !RequiredString(Muscle, TEXT("landmark_status"), LandmarkStatus) ||
            MappingKind != TEXT("coarse_segment_proxy") ||
            LandmarkStatus != TEXT("coordinates_pending_surface_landmark_review") ||
            !Muscle->TryGetArrayField(TEXT("segment_bones"), Segments) ||
            !Segments || Segments->Num() != 2)
        {
            ValidationErrors.Add(TEXT("Malformed muscle entry or unverified anatomical landmark declaration."));
            return false;
        }
        if (UniqueIds.Contains(Id))
        {
            ValidationErrors.Add(FString::Printf(TEXT("Duplicate muscle ID: %s"), *Id));
            return false;
        }
        UniqueIds.Add(Id);
        if (Side != TEXT("left") && Side != TEXT("right") && Side != TEXT("midline"))
        {
            ValidationErrors.Add(FString::Printf(TEXT("Invalid side for muscle '%s'."), *Id));
            return false;
        }

        FMhrMuscleSegmentBinding Binding;
        Binding.Id = FName(*Id);
        Binding.DisplayName = FText::FromString(DisplayName);
        Binding.Side = FName(*Side);
        Binding.LandmarkStatus = FName(*LandmarkStatus);
        TSet<FString> UniqueSegments;
        for (const TSharedPtr<FJsonValue>& SegmentValue : *Segments)
        {
            if (!SegmentValue.IsValid() || SegmentValue->Type != EJson::String)
            {
                ValidationErrors.Add(FString::Printf(TEXT("Non-string segment bone in muscle '%s'."), *Id));
                return false;
            }
            const FString Segment = SegmentValue->AsString();
            if (Segment.IsEmpty() || !CanonicalNames.Contains(Segment) || UniqueSegments.Contains(Segment))
            {
                ValidationErrors.Add(FString::Printf(TEXT("Unknown or duplicate segment bone in muscle '%s'."), *Id));
                return false;
            }
            UniqueSegments.Add(Segment);
            Binding.SegmentBones.Add(FName(*Segment));
        }
        Candidate.Add(MoveTemp(Binding));
    }

    // Publish atomically only after every validation has succeeded.
    Bindings = MoveTemp(Candidate);
    bRegistryValid = true;
    return true;
}
