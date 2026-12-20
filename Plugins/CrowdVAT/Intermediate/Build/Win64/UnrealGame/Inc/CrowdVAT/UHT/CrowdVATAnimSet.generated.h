// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "CrowdVATAnimSet.h"

#ifdef CROWDVAT_CrowdVATAnimSet_generated_h
#error "CrowdVATAnimSet.generated.h already included, missing '#pragma once' in CrowdVATAnimSet.h"
#endif
#define CROWDVAT_CrowdVATAnimSet_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ReflectedTypeAccessors.h"
#include "Templates/IsUEnumClass.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS

// ********** Begin ScriptStruct FCrowdVATClip *****************************************************
struct Z_Construct_UScriptStruct_FCrowdVATClip_Statics;
CROWDVAT_API UScriptStruct* Z_Construct_UScriptStruct_FCrowdVATClip(ETypeConstructPhase);

#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_29_GENERATED_BODY \
	friend struct ::Z_Construct_UScriptStruct_FCrowdVATClip_Statics; \
	UE_NODEBUG static UScriptStruct* StaticStruct() { return Z_Construct_UScriptStruct_FCrowdVATClip(ETypeConstructPhase::Inner); }


struct FCrowdVATClip;
// ********** End ScriptStruct FCrowdVATClip *******************************************************

// ********** Begin ScriptStruct FCrowdVATSet ******************************************************
struct Z_Construct_UScriptStruct_FCrowdVATSet_Statics;
CROWDVAT_API UScriptStruct* Z_Construct_UScriptStruct_FCrowdVATSet(ETypeConstructPhase);

#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_41_GENERATED_BODY \
	friend struct ::Z_Construct_UScriptStruct_FCrowdVATSet_Statics; \
	UE_NODEBUG static UScriptStruct* StaticStruct() { return Z_Construct_UScriptStruct_FCrowdVATSet(ETypeConstructPhase::Inner); }


struct FCrowdVATSet;
// ********** End ScriptStruct FCrowdVATSet ********************************************************

// ********** Begin ScriptStruct FCrowdVATMood *****************************************************
struct Z_Construct_UScriptStruct_FCrowdVATMood_Statics;
CROWDVAT_API UScriptStruct* Z_Construct_UScriptStruct_FCrowdVATMood(ETypeConstructPhase);

#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_53_GENERATED_BODY \
	friend struct ::Z_Construct_UScriptStruct_FCrowdVATMood_Statics; \
	UE_NODEBUG static UScriptStruct* StaticStruct() { return Z_Construct_UScriptStruct_FCrowdVATMood(ETypeConstructPhase::Inner); }


struct FCrowdVATMood;
// ********** End ScriptStruct FCrowdVATMood *******************************************************

// ********** Begin Class UCrowdVATAnimSet *********************************************************
struct Z_Construct_UClass_UCrowdVATAnimSet_Statics;
CROWDVAT_API UClass* Z_Construct_UClass_UCrowdVATAnimSet(ETypeConstructPhase);

#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_62_INCLASS_NO_PURE_DECLS \
private: \
	friend struct ::Z_Construct_UClass_UCrowdVATAnimSet_Statics; \
	friend CROWDVAT_API UClass* ::Z_Construct_UClass_UCrowdVATAnimSet(ETypeConstructPhase); \
public: \
	DECLARE_CLASS2(UCrowdVATAnimSet, UPrimaryDataAsset, COMPILED_IN_FLAGS(0), CASTCLASS_None, TEXT("/Script/CrowdVAT"), Z_Construct_UClass_UCrowdVATAnimSet) \
	DECLARE_SERIALIZER(UCrowdVATAnimSet)


#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_62_ENHANCED_CONSTRUCTORS \
	/** Standard constructor, called after all reflected properties have been initialized */ \
	NO_API UCrowdVATAnimSet(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get()); \
	/** Deleted move- and copy-constructors, should never be used */ \
	UCrowdVATAnimSet(UCrowdVATAnimSet&&) = delete; \
	UCrowdVATAnimSet(const UCrowdVATAnimSet&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, UCrowdVATAnimSet); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(UCrowdVATAnimSet); \
	DEFINE_DEFAULT_OBJECT_INITIALIZER_CONSTRUCTOR_CALL(UCrowdVATAnimSet) \
	NO_API virtual ~UCrowdVATAnimSet();


#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_59_PROLOG
#define FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_62_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_62_INCLASS_NO_PURE_DECLS \
	FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h_62_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class UCrowdVATAnimSet;

// ********** End Class UCrowdVATAnimSet ***********************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_Temp_crowdvat_pkg_HostProject_Plugins_CrowdVAT_Source_CrowdVAT_Public_CrowdVATAnimSet_h

// ********** Begin Enum ECrowdVATMode *************************************************************
#define FOREACH_ENUM_ECROWDVATMODE(op) \
	op(ECrowdVATMode::Single) \
	op(ECrowdVATMode::RandomLoops) \
	op(ECrowdVATMode::StateMachine) 

enum class ECrowdVATMode : uint8;
template<> struct TIsUEnumClass<ECrowdVATMode> { enum { Value = true }; };
template<> UE_NODEBUG CROWDVAT_NON_ATTRIBUTED_API UEnum* StaticEnum<ECrowdVATMode>();
// ********** End Enum ECrowdVATMode ***************************************************************

PRAGMA_ENABLE_DEPRECATION_WARNINGS
