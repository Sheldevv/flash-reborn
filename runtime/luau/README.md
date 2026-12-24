# Luau runtime folder

This folder ships with exports that contain Luau scripts. The Haxe/Lime exporter copies
`runtime/luau` to `<export>/luau/runtime` and `runtime/shared` to `<export>/luau/shared`.

Status: **Planned / partial**

- Implemented: Luau scripts are project resources (`.fbr` → `scripts[]` with
  `"language": "luau"`), edited with syntax highlighting in Studio, validated as
  resource data, written to `<export>/luau/scripts/<id>.luau`, and copied here.
- Planned: executing Luau through hxluau inside the Haxe player. hxluau supports cpp
  targets only, so HTML5 builds cannot embed Luau.
- Current runtime behavior: `runtime/haxe/source/flashreborn/LuauHost.hx` logs one clear
  message per run when Luau scripts are present. It does not execute them.
