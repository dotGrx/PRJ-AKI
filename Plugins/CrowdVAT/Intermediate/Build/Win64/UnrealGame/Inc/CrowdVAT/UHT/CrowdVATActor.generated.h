// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "CrowdVATActor.h"

#ifdef CROWDVAT_CrowdVATActor_generated_h
#error "CrowdVATActor.generated.h already included, missing '#pragma once' in CrowdVATActor.h"
#endif
#define CROWDVAT_CrowdVATActor_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ReflectedTypeAccessors.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS
class UCrowdVATAnimSet;
class UCrowdVATComponent;
class UCrowdVATCrowdAsset;
class UCrowdVATCrowdSet;
enum class ECrowdVATMode : uint8;

// ********** Begin Class ACrowdVATActor ***********************************************************
#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_RPC_WRAPPERS_NO_PURE_DECLS \
	DECLARE_FUNCTION(execGetLayerPeople); \
	DECLARE_FUNCTION(execGetLayerDeal); \
	DECLARE_FUNCTION(execGetLayerMembers); \
	DECLARE_FUNCTION(execNumLayerMembers); \
	DECLARE_FUNCTION(execAddMembers); \
	DECLARE_FUNCTION(execSetLayerDeal); \
	DECLARE_FUNCTION(execSetLayerAnimation); \
	DECLARE_FUNCTION(execSetLayerPeople); \
	DECLARE_FUNCTION(execRemoveLayer); \
	DECLARE_FUNCTION(execAddLayer); \
	DECLARE_FUNCTION(execFindLayer); \
	DECLARE_FUNCTION(execNumLayers); \
	DECLARE_FUNCTION(execNumMembers); \
	DECLARE_FUNCTION(execIsAssetDriven); \
	DECLARE_FUNCTION(execGetLoadedCrowds); \
	DECLARE_FUNCTION(execReshuffle); \
	DECLARE_FUNCTION(execRebuildCrowd); \
	DECLARE_FUNCTION(execLoadCrowdAsset);


struct Z_Construct_UClass_ACrowdVATActor_Statics;
CROWDVAT_API UClass* Z_Construct_UClass_ACrowdVATActor(ETypeConstructPhase);

#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_INCLASS_NO_PURE_DECLS \
private: \
	friend struct ::Z_Construct_UClass_ACrowdVATActor_Statics; \
	friend CROWDVAT_API UClass* ::Z_Construct_UClass_ACrowdVATActor(ETypeConstructPhase); \
public: \
	DECLARE_CLASS2(ACrowdVATActor, AActor, COMPILED_IN_FLAGS(0 | CLASS_Config), CASTCLASS_None, TEXT("/Script/CrowdVAT"), Z_Construct_UClass_ACrowdVATActor) \
	DECLARE_SERIALIZER(ACrowdVATActor)


#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_ENHANCED_CONSTRUCTORS \
	/** Deleted move- and copy-constructors, should never be used */ \
	ACrowdVATActor(ACrowdVATActor&&) = delete; \
	ACrowdVATActor(const ACrowdVATActor&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, ACrowdVATActor); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(ACrowdVATActor); \
	DEFINE_DEFAULT_OBJECT_INITIALIZER_CONSTRUCTOR_CALL(ACrowdVATActor) \
	NO_API virtual ~ACrowdVATActor();


#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_18_PROLOG
#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_RPC_WRAPPERS_NO_PURE_DECLS \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_INCLASS_NO_PURE_DECLS \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h_21_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class ACrowdVATActor;

// ********** End Class ACrowdVATActor *************************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATActor_h

PRAGMA_ENABLE_DEPRECATION_WARNINGS
