// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "CrowdVATLibrary.h"

#ifdef CROWDVAT_CrowdVATLibrary_generated_h
#error "CrowdVATLibrary.generated.h already included, missing '#pragma once' in CrowdVATLibrary.h"
#endif
#define CROWDVAT_CrowdVATLibrary_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ReflectedTypeAccessors.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS
class ACrowdVATActor;
class UCrowdVATCrowdAsset;
class UObject;

// ********** Begin Class UCrowdVATLibrary *********************************************************
#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_RPC_WRAPPERS_NO_PURE_DECLS \
	DECLARE_FUNCTION(execGetCrowdTimeScale); \
	DECLARE_FUNCTION(execSetCrowdTimeScale); \
	DECLARE_FUNCTION(execSetCrowdMood); \
	DECLARE_FUNCTION(execSpawnCrowd);


struct Z_Construct_UClass_UCrowdVATLibrary_Statics;
CROWDVAT_API UClass* Z_Construct_UClass_UCrowdVATLibrary(ETypeConstructPhase);

#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_INCLASS_NO_PURE_DECLS \
private: \
	friend struct ::Z_Construct_UClass_UCrowdVATLibrary_Statics; \
	friend CROWDVAT_API UClass* ::Z_Construct_UClass_UCrowdVATLibrary(ETypeConstructPhase); \
public: \
	DECLARE_CLASS2(UCrowdVATLibrary, UBlueprintFunctionLibrary, COMPILED_IN_FLAGS(0), CASTCLASS_None, TEXT("/Script/CrowdVAT"), Z_Construct_UClass_UCrowdVATLibrary) \
	DECLARE_SERIALIZER(UCrowdVATLibrary)


#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_ENHANCED_CONSTRUCTORS \
	/** Standard constructor, called after all reflected properties have been initialized */ \
	NO_API UCrowdVATLibrary(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get()); \
	/** Deleted move- and copy-constructors, should never be used */ \
	UCrowdVATLibrary(UCrowdVATLibrary&&) = delete; \
	UCrowdVATLibrary(const UCrowdVATLibrary&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, UCrowdVATLibrary); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(UCrowdVATLibrary); \
	DEFINE_DEFAULT_OBJECT_INITIALIZER_CONSTRUCTOR_CALL(UCrowdVATLibrary) \
	NO_API virtual ~UCrowdVATLibrary();


#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_12_PROLOG
#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_RPC_WRAPPERS_NO_PURE_DECLS \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_INCLASS_NO_PURE_DECLS \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h_15_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class UCrowdVATLibrary;

// ********** End Class UCrowdVATLibrary ***********************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATLibrary_h

PRAGMA_ENABLE_DEPRECATION_WARNINGS
