// Builds Niagara systems headlessly from a JSON spec through the Niagara external-edit API, so an effect's numbers live in data
// and a rebuild is one command.
// 
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMNiagara -mode=build [-spec=<json file>]
//       Builds every system of the spec (default Assets/ue_data/def_jam_particles.json), from scratch each time.
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMNiagara -mode=dump -emitter=<emitter asset>[,<another>...] [-out=<text file>]
//       A template emitter's scripts, modules, inputs (name, type, value), renderer and emitter properties.
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMNiagara -mode=module -module=<script asset> [-out=<text file>]
//       A module's or dynamic input's inputs.
//   UnrealEditor-Cmd PRJAKI.uproject -run=NMNiagara -mode=inspect -system=<system asset> [-out=<text file>]
//       The same listing for every emitter of a built system.
// 
// Spec:
//   { "path": "/Game/...", "systems": [ { "name": "NS_X", "system": {merged into the system's properties},
//       "user": [ { "name": "User.X", "type": "float|int|bool|vec2|vec3|vec4|color|position|quat", "value": ... } ],
//       "emitters": [ { "name": "...", "template": "<emitter asset>", "ops": [ ... ] } ] } ] }
// Ops (in order):
//   { "op": "emitter", "json": {...} }                       merge into the emitter's properties (bLocalSpace, ...)
//   { "op": "renderer", "index": 0, "json": {...} }          merge into a renderer's properties
//   { "op": "add_renderer", "class": "/Script/Niagara.NiagaraSpriteRendererProperties", "json": {...} }
//   { "op": "remove_renderer", "index": 0 }
//   { "op": "add", "script": S, "module": "<script asset>", "after": M, "as": alias }
//   { "op": "add_params", "script": S, "after": M, "as": alias, "params": [ { "name": "Particles.X", "type": T, "value": V } ] }
//   { "op": "remove", "script": S, "module": M }
//   { "op": "enable", "script": S, "module": M, "value": false }
//   { "op": "set", "script": S, "module": M, "input": "Name" or ["Name", "Nested", ...], "value": V }
// S is EmitterSpawnScript, EmitterUpdateScript, ParticleSpawnScript or ParticleUpdateScript. A value V is:
//   a number, a bool, an array of 2..4 numbers      a literal of the input's own type
//   a string                                        an enum value by its display name
//   { "hlsl": "expression" }                        a custom expression
//   { "link": "Emitter.X", "type": T }              a linked parameter (type: the input's own when left out)
//   { "range": [min, max] }                         a uniform random range (numbers, or arrays for vectors)
//   { "dynamic": "<script asset>", "inputs": [ ["Name", V], ... ] }   a dynamic input and its own inputs

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NMNiagaraCommandlet.generated.h"

UCLASS()
class UNMNiagaraCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNMNiagaraCommandlet();

	virtual int32 Main(const FString& Params) override;
};
