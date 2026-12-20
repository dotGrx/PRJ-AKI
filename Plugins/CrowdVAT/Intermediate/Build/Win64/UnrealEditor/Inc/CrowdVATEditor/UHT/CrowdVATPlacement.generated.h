// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "CrowdVATPlacement.h"

#ifdef CROWDVATEDITOR_CrowdVATPlacement_generated_h
#error "CrowdVATPlacement.generated.h already included, missing '#pragma once' in CrowdVATPlacement.h"
#endif
#define CROWDVATEDITOR_CrowdVATPlacement_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ReflectedTypeAccessors.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS
class ACrowdVATActor;
class UCrowdVATAnimSet;
class UCrowdVATCrowdAsset;
class UCrowdVATCrowdSet;
class UCrowdVATEditSettings;

// ********** Begin ScriptStruct FCrowdVATMemberRef ************************************************
struct Z_Construct_UScriptStruct_FCrowdVATMemberRef_Statics;
CROWDVATEDITOR_API UScriptStruct* Z_Construct_UScriptStruct_FCrowdVATMemberRef(ETypeConstructPhase);

#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_23_GENERATED_BODY \
	friend struct ::Z_Construct_UScriptStruct_FCrowdVATMemberRef_Statics; \
	UE_NODEBUG static UScriptStruct* StaticStruct() { return Z_Construct_UScriptStruct_FCrowdVATMemberRef(ETypeConstructPhase::Inner); }


struct FCrowdVATMemberRef;
// ********** End ScriptStruct FCrowdVATMemberRef **************************************************

// ********** Begin Class UCrowdVATEditorLibrary ***************************************************
#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_RPC_WRAPPERS_NO_PURE_DECLS \
	DECLARE_FUNCTION(execIsCrowdEditingModeActive); \
	DECLARE_FUNCTION(execActivateCrowdEditingMode); \
	DECLARE_FUNCTION(execNewCrowdSet); \
	DECLARE_FUNCTION(execReshuffleLevelCrowd); \
	DECLARE_FUNCTION(execConvertLevelCrowdToSet); \
	DECLARE_FUNCTION(execGetLevelCrowdActor); \
	DECLARE_FUNCTION(execNewCrowdAsset); \
	DECLARE_FUNCTION(execClearLevelCrowd); \
	DECLARE_FUNCTION(execLoadCrowdAssetForEditing); \
	DECLARE_FUNCTION(execSaveCrowdToAsset); \
	DECLARE_FUNCTION(execCrowdMembersNear); \
	DECLARE_FUNCTION(execCountCrowdMembers); \
	DECLARE_FUNCTION(execGroundCrowd); \
	DECLARE_FUNCTION(execEraseCrowd); \
	DECLARE_FUNCTION(execPlaceCrowdLine); \
	DECLARE_FUNCTION(execPlaceCrowdGrid); \
	DECLARE_FUNCTION(execPlaceCrowdMember); \
	DECLARE_FUNCTION(execPaintCrowd);


struct Z_Construct_UClass_UCrowdVATEditorLibrary_Statics;
CROWDVATEDITOR_API UClass* Z_Construct_UClass_UCrowdVATEditorLibrary(ETypeConstructPhase);

#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_INCLASS_NO_PURE_DECLS \
private: \
	friend struct ::Z_Construct_UClass_UCrowdVATEditorLibrary_Statics; \
	friend CROWDVATEDITOR_API UClass* ::Z_Construct_UClass_UCrowdVATEditorLibrary(ETypeConstructPhase); \
public: \
	DECLARE_CLASS2(UCrowdVATEditorLibrary, UBlueprintFunctionLibrary, COMPILED_IN_FLAGS(0), CASTCLASS_None, TEXT("/Script/CrowdVATEditor"), Z_Construct_UClass_UCrowdVATEditorLibrary) \
	DECLARE_SERIALIZER(UCrowdVATEditorLibrary)


#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_ENHANCED_CONSTRUCTORS \
	/** Standard constructor, called after all reflected properties have been initialized */ \
	NO_API UCrowdVATEditorLibrary(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get()); \
	/** Deleted move- and copy-constructors, should never be used */ \
	UCrowdVATEditorLibrary(UCrowdVATEditorLibrary&&) = delete; \
	UCrowdVATEditorLibrary(const UCrowdVATEditorLibrary&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, UCrowdVATEditorLibrary); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(UCrowdVATEditorLibrary); \
	DEFINE_DEFAULT_OBJECT_INITIALIZER_CONSTRUCTOR_CALL(UCrowdVATEditorLibrary) \
	NO_API virtual ~UCrowdVATEditorLibrary();


#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_86_PROLOG
#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_RPC_WRAPPERS_NO_PURE_DECLS \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_INCLASS_NO_PURE_DECLS \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h_89_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class UCrowdVATEditorLibrary;

// ********** End Class UCrowdVATEditorLibrary *****************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATPlacement_h

PRAGMA_ENABLE_DEPRECATION_WARNINGS
