package flashreborn;

// Base class for Haxe scripts compiled into a Flash: Reborn runtime build.
//
// Contract (see docs/SCRIPTING.md):
//   package project.scripts;
//   class Script_<scriptId> extends flashreborn.Script {
//       override public function onStart():Void { ... }
//       override public function onUpdate(dt:Float):Void { ... }
//       override public function onMessage(name:String, payload:String):Void { ... }
//       override public function onDestroy():Void { ... }
//   }
// The exporter copies the script source to source/project/scripts/Script_<scriptId>.hx and
// generates flashreborn.generated.ScriptRegistry, which calls host.add("<scriptId>", new ...()).
// "self" is the target object's name when the script is attached to an object (empty = global).
class Script
{
	public var id:String = "";
	public var name:String = "";
	public var self:String = "";
	public var sceneId:String = "";
	public var runtime:Runtime = null;

	public function new() {}

	// ---- Lifecycle overrides -------------------------------------------------

	public function onStart():Void {}

	public function onUpdate(dt:Float):Void {}

	public function onMessage(name:String, payload:String):Void {}

	public function onDestroy():Void {}

	// ---- Convenience API (all calls go through the shared Runtime API) --------

	public function log(message:String):Void
	{
		if (runtime != null) runtime.log(message);
	}

	public function getVar(name:String):Dynamic
	{
		return runtime.getVariable(name);
	}

	public function setVar(name:String, value:Dynamic):Void
	{
		runtime.setVariable(name, value);
	}

	// Empty object or "self" resolves to this script's target object.
	public function target(object:String):String
	{
		return (object == null || object == "" || object == "self") ? self : object;
	}

	public function getProp(object:String, property:String):Dynamic
	{
		return runtime.getProperty(target(object), property);
	}

	public function setProp(object:String, property:String, value:Dynamic):Void
	{
		runtime.setProperty(target(object), property, value);
	}

	public function exists(object:String):Bool
	{
		return runtime.objectExists(target(object));
	}

	public function destroy(object:String):Void
	{
		runtime.destroyObject(target(object));
	}

	public function spawn(name:String, x:Float, y:Float):Bool
	{
		return runtime.spawnObject(name, x, y);
	}

	public function gotoScene(sceneNameOrId:String):Void
	{
		runtime.gotoScene(sceneNameOrId);
	}

	public function nextScene():Void
	{
		runtime.nextScene();
	}

	public function gotoFrame(object:String, frame:Int, play:Bool = true):Void
	{
		runtime.gotoFrame(target(object), frame, play);
	}

	public function playSound(assetName:String):Void
	{
		runtime.playSound(assetName);
	}

	public function emit(message:String, payload:String = ""):Void
	{
		runtime.emit(message, payload);
	}

	public function keyPressed(key:String):Bool
	{
		return runtime.keyPressed(key);
	}

	public function keyJustPressed(key:String):Bool
	{
		return runtime.keyJustPressed(key);
	}

	public function keyJustReleased(key:String):Bool
	{
		return runtime.keyJustReleased(key);
	}

	public function mousePressed():Bool
	{
		return runtime.mousePressed();
	}

	public function mouseJustPressed():Bool
	{
		return runtime.mouseJustPressed();
	}

	public function mouseX():Float
	{
		return runtime.mouseX();
	}

	public function mouseY():Float
	{
		return runtime.mouseY();
	}

	public function collides(a:String, b:String):Bool
	{
		return runtime.objectsCollide(target(a), target(b));
	}

	public function elapsed():Float
	{
		return runtime.elapsedTime();
	}

	public function delta():Float
	{
		return runtime.deltaTimeValue();
	}
}
