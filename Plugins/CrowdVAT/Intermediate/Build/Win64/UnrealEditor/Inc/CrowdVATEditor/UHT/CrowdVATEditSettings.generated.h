// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "CrowdVATEditSettings.h"

#ifdef CROWDVATEDITOR_CrowdVATEditSettings_generated_h
#error "CrowdVATEditSettings.generated.h already included, missing '#pragma once' in CrowdVATEditSettings.h"
#endif
#define CROWDVATEDITOR_CrowdVATEditSettings_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ReflectedTypeAccessors.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS

// ********** Begin Class UCrowdVATEditSettings ****************************************************
#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_RPC_WRAPPERS_NO_PURE_DECLS \
	DECLARE_FUNCTION(execGetLayerOptions);


struct Z_Construct_UClass_UCrowdVATEditSettings_Statics;
CROWDVATEDITOR_API UClass* Z_Construct_UClass_UCrowdVATEditSettings(ETypeConstructPhase);

#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_INCLASS_NO_PURE_DECLS \
private: \
	friend struct ::Z_Construct_UClass_UCrowdVATEditSettings_Statics; \
	friend CROWDVATEDITOR_API UClass* ::Z_Construct_UClass_UCrowdVATEditSettings(ETypeConstructPhase); \
public: \
	DECLARE_CLASS2(UCrowdVATEditSettings, UObject, COMPILED_IN_FLAGS(0 | CLASS_Config), CASTCLASS_None, TEXT("/Script/CrowdVATEditor"), Z_Construct_UClass_UCrowdVATEditSettings) \
	DECLARE_SERIALIZER(UCrowdVATEditSettings) \
	static constexpr const TCHAR* StaticConfigName() {return TEXT("EditorPerProjectUserSettings");} \



#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_ENHANCED_CONSTRUCTORS \
	/** Standard constructor, called after all reflected properties have been initialized */ \
	NO_API UCrowdVATEditSettings(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get()); \
	/** Deleted move- and copy-constructors, should never be used */ \
	UCrowdVATEditSettings(UCrowdVATEditSettings&&) = delete; \
	UCrowdVATEditSettings(const UCrowdVATEditSettings&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, UCrowdVATEditSettings); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(UCrowdVATEditSettings); \
	DEFINE_DEFAULT_OBJECT_INITIALIZER_CONSTRUCTOR_CALL(UCrowdVATEditSettings) \
	NO_API virtual ~UCrowdVATEditSettings();


#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_17_PROLOG
#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_RPC_WRAPPERS_NO_PURE_DECLS \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_INCLASS_NO_PURE_DECLS \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h_20_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class UCrowdVATEditSettings;

// ********** End Class UCrowdVATEditSettings ******************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Public_CrowdVATEditSettings_h

PRAGMA_ENABLE_DEPRECATION_WARNINGS
