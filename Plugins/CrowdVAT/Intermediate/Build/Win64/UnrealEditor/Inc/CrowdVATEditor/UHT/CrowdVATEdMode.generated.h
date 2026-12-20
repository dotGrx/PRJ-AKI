// Copyright Epic Games, Inc. All Rights Reserved.
/*===========================================================================
	Generated code exported from UnrealHeaderTool.
	DO NOT modify this manually! Edit the corresponding .h files instead!
===========================================================================*/

// IWYU pragma: private, include "CrowdVATEdMode.h"

#ifdef CROWDVATEDITOR_CrowdVATEdMode_generated_h
#error "CrowdVATEdMode.generated.h already included, missing '#pragma once' in CrowdVATEdMode.h"
#endif
#define CROWDVATEDITOR_CrowdVATEdMode_generated_h

#include "UObject/ObjectMacros.h"
#include "UObject/ReflectedTypeAccessors.h"
#include "Templates/IsUEnumClass.h"
#include "UObject/ScriptMacros.h"

PRAGMA_DISABLE_DEPRECATION_WARNINGS

// ********** Begin Class UCrowdVATEdMode **********************************************************
struct Z_Construct_UClass_UCrowdVATEdMode_Statics;
CROWDVATEDITOR_API UClass* Z_Construct_UClass_UCrowdVATEdMode(ETypeConstructPhase);

#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h_32_INCLASS_NO_PURE_DECLS \
private: \
	friend struct ::Z_Construct_UClass_UCrowdVATEdMode_Statics; \
	friend CROWDVATEDITOR_API UClass* ::Z_Construct_UClass_UCrowdVATEdMode(ETypeConstructPhase); \
public: \
	DECLARE_CLASS2(UCrowdVATEdMode, UBaseLegacyWidgetEdMode, COMPILED_IN_FLAGS(0), CASTCLASS_None, TEXT("/Script/CrowdVATEditor"), Z_Construct_UClass_UCrowdVATEdMode) \
	DECLARE_SERIALIZER(UCrowdVATEdMode)


#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h_32_ENHANCED_CONSTRUCTORS \
	/** Deleted move- and copy-constructors, should never be used */ \
	UCrowdVATEdMode(UCrowdVATEdMode&&) = delete; \
	UCrowdVATEdMode(const UCrowdVATEdMode&) = delete; \
	DECLARE_VTABLE_PTR_HELPER_CTOR(NO_API, UCrowdVATEdMode); \
	DEFINE_VTABLE_PTR_HELPER_CTOR_CALLER(UCrowdVATEdMode); \
	DEFINE_DEFAULT_CONSTRUCTOR_CALL(UCrowdVATEdMode) \
	NO_API virtual ~UCrowdVATEdMode();


#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h_29_PROLOG
#define FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h_32_GENERATED_BODY \
PRAGMA_DISABLE_DEPRECATION_WARNINGS \
public: \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h_32_INCLASS_NO_PURE_DECLS \
	FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h_32_ENHANCED_CONSTRUCTORS \
private: \
PRAGMA_ENABLE_DEPRECATION_WARNINGS


class UCrowdVATEdMode;

// ********** End Class UCrowdVATEdMode ************************************************************

#undef CURRENT_FILE_ID
#define CURRENT_FILE_ID FID_NMR_Plugins_CrowdVAT_Source_CrowdVATEditor_Private_CrowdVATEdMode_h

// ********** Begin Enum ECrowdVATTool *************************************************************
#define FOREACH_ENUM_ECROWDVATTOOL(op) \
	op(ECrowdVATTool::Select) \
	op(ECrowdVATTool::Deselect) \
	op(ECrowdVATTool::Ground) \
	op(ECrowdVATTool::Paint) \
	op(ECrowdVATTool::Grid) \
	op(ECrowdVATTool::Line) \
	op(ECrowdVATTool::Single) \
	op(ECrowdVATTool::Erase) 

enum class ECrowdVATTool : uint8;
template<> struct TIsUEnumClass<ECrowdVATTool> { enum { Value = true }; };
template<> UE_NODEBUG CROWDVATEDITOR_NON_ATTRIBUTED_API UEnum* StaticEnum<ECrowdVATTool>();
// ********** End Enum ECrowdVATTool ***************************************************************

PRAGMA_ENABLE_DEPRECATION_WARNINGS
