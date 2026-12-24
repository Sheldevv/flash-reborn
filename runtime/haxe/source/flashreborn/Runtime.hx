package flashreborn;

import flixel.FlxG;
import flixel.input.FlxInput.FlxInputState;
import flixel.input.keyboard.FlxKey;
import flixel.util.FlxColor;
import flashreborn.generated.ScriptRegistry;
import flashreborn.Types.AssetData;
import flashreborn.Types.ProjectData;
import flashreborn.Types.SceneData;
import openfl.utils.AssetType;
import openfl.utils.Assets;

typedef RuntimeMessage = { message:String, payload:String };

// Shared runtime gateway. Holds the parsed project, live scene world, asset
// provider, Haxe script host and global variables, and implements the same
// Runtime API as include/flashreborn/runtime/RuntimeApi.h so Haxe scripts and
// the C++ IR executor behave the same way.
class Runtime
{
	public static inline var ASSET_BASE = "assets/project/assets/";

	public var project:ProjectData;
	public var world:RuntimeWorld;
	public var assets:AssetProvider;
	public var scripts:ScriptHost;
	public var luau:LuauHost;
	public var logLines:Array<String> = [];
	public var maxLogLines:Int = 500;
	public var variables:Map<String, Dynamic> = new Map();
	public var elapsed:Float = 0;
	public var deltaTime:Float = 0;
	public var startupSceneIndex:Int = -1;

	var pendingScene:Int = -1;
	var pendingMessages:Array<RuntimeMessage> = [];
	var frameCounter:Int = 0;
	var missingLogged:Map<String, Bool> = new Map();

	// Alias used by RuntimeWorld for asset lookups.
	public var assetProvider(get, never):AssetProvider;
	function get_assetProvider():AssetProvider return assets;

	public function new(project:ProjectData)
	{
		this.project = project;
		world = new RuntimeWorld(this);
		assets = new AssetProvider(ASSET_BASE);
		assets.runtime = this;
		scripts = new ScriptHost(this);
		ScriptRegistry.register(scripts);
		scripts.bindMetadata();
		luau = new LuauHost(this);
		luau.addFromProject();
		luau.reportUnavailable();
		startupSceneIndex = project.entrySceneIndex();
	}

	// ---- Lifecycle -----------------------------------------------------------

	public function start():Void
	{
		if (project.scenes.length == 0)
		{
			log("Project has no scenes.");
			return;
		}
		loadScene(startupSceneIndex < 0 ? 0 : startupSceneIndex);
	}

	public function currentScene():SceneData
	{
		return world.scene;
	}

	public function sceneId():String
	{
		return world.scene != null ? world.scene.id : "";
	}

	function loadScene(index:Int):Void
	{
		if (project.scenes.length == 0) return;
		if (index < 0 || index >= project.scenes.length) index = 0;
		var prev = world.scene;
		if (prev != null) scripts.stopForScene(prev.id);
		pendingMessages = [];
		world.loadScene(index);
		var scene = world.scene;
		if (scene != null) scripts.startForScene(scene.id);
	}

	public function update(dt:Float):Void
	{
		frameCounter++;
		deltaTime = dt;
		if (dt > 0) elapsed += dt;
		if (pendingScene >= 0)
		{
			var next = pendingScene;
			pendingScene = -1;
			loadScene(next);
		}
		world.update(dt);
		scripts.update(dt, sceneId());
		flushMessages();
	}

	public function flushMessages():Void
	{
		var guard = 0;
		while (pendingMessages.length > 0 && guard < 256)
		{
			guard++;
			var batch = pendingMessages;
			pendingMessages = [];
			var sid = sceneId();
			for (m in batch)
			{
				scripts.onMessage(m.message, m.payload, sid);
			}
		}
		if (guard >= 256) pendingMessages = [];
	}

	// ---- Logging -------------------------------------------------------------

	public function log(message:String):Void
	{
		var line = message == null ? "" : message;
		logLines.push(line);
		while (logLines.length > maxLogLines) logLines.shift();
		trace("[FlashReborn] " + line);
	}

	public function logMissingBitmap(assetId:String, objectName:String):Void
	{
		var key = "bitmap:" + assetId + ":" + objectName;
		if (missingLogged.exists(key)) return;
		missingLogged.set(key, true);
		var asset = project.findAsset(assetId);
		if (asset != null)
			log("Missing bitmap for object '" + objectName + "' (asset '" + asset.name + "', path " + asset.path + ")");
		else
			log("Missing bitmap for object '" + objectName + "' (unknown asset '" + assetId + "')");
	}

	public function logMissingSymbol(symbolId:String, objectName:String):Void
	{
		var key = "symbol:" + symbolId + ":" + objectName;
		if (missingLogged.exists(key)) return;
		missingLogged.set(key, true);
		log("Missing symbol for object '" + objectName + "' (symbol id '" + symbolId + "')");
	}

	public function logMissingSound(assetId:String, soundName:String):Void
	{
		var key = "sound:" + assetId + ":" + soundName;
		if (missingLogged.exists(key)) return;
		missingLogged.set(key, true);
		log("Missing sound for '" + soundName + "' (asset '" + assetId + "')");
	}

	// ---- Variables -----------------------------------------------------------

	public function hasVariable(name:String):Bool
	{
		return variables.exists(name);
	}

	public function getVariable(name:String):Dynamic
	{
		if (name == null) return 0;
		return variables.exists(name) ? variables.get(name) : 0;
	}

	public function setVariable(name:String, value:Dynamic):Void
	{
		if (name == null || name == "") return;
		variables.set(name, normalizeValue(value));
	}

	// ---- Object API ----------------------------------------------------------

	public function objectExists(objectName:String):Bool
	{
		return world.findNode(objectName) != null;
	}

	public function getProperty(objectName:String, property:String):Dynamic
	{
		var node = world.findNode(objectName);
		if (node == null) return 0;
		return world.getProperty(node, property);
	}

	public function setProperty(objectName:String, property:String, value:Dynamic):Void
	{
		var node = world.findNode(objectName);
		if (node == null) return;
		world.setProperty(node, property, value);
	}

	public function destroyObject(objectName:String):Bool
	{
		return world.destroyByName(objectName);
	}

	public function spawnObject(name:String, x:Float, y:Float):Bool
	{
		return world.spawn(name, x, y);
	}

	public function gotoFrame(objectName:String, frame:Int, play:Bool = true):Void
	{
		var node = world.findNode(objectName);
		if (node != null) world.gotoFrame(node, frame, play);
	}

	public function objectsCollide(aName:String, bName:String):Bool
	{
		return world.objectsCollide(aName, bName);
	}

	public function pointInObject(objectName:String, x:Float, y:Float):Bool
	{
		var node = world.findNode(objectName);
		if (node == null) return false;
		return world.pointInNode(node, x, y);
	}

	// ---- Scenes and messages -------------------------------------------------

	public function gotoScene(sceneNameOrId:String):Void
	{
		var index = project.findSceneIndex(sceneNameOrId);
		if (index < 0)
		{
			log("gotoScene: unknown scene '" + sceneNameOrId + "'");
			return;
		}
		pendingScene = index;
	}

	public function nextScene():Void
	{
		if (project.scenes.length == 0) return;
		pendingScene = (world.sceneIndex + 1) % project.scenes.length;
	}

	public function emit(message:String, payload:String = ""):Void
	{
		if (message == null) return;
		pendingMessages.push({ message: message, payload: payload == null ? "" : payload });
	}

	// ---- Audio ---------------------------------------------------------------

	public function playSound(assetNameOrId:String):Void
	{
		var asset:AssetData = project.findAsset(assetNameOrId);
		if (asset == null)
		{
			log("playSound: unknown asset '" + assetNameOrId + "'");
			return;
		}
		var sound = assets.getSound(asset.path);
		if (sound != null) FlxG.sound.play(sound);
	}

	// ---- Input ---------------------------------------------------------------

	public static function normalizeKeyName(name:String):String
	{
		if (name == null) return "";
		var s = StringTools.trim(name).toUpperCase();
		if (s == " ") s = "SPACE";
		if (StringTools.startsWith(s, "ARROW")) s = s.substr(5);
		if (s == "ESC") s = "ESCAPE";
		if (s == "RETURN") s = "ENTER";
		if (s == "CONTROL") s = "CTRL";
		return s;
	}

	public function keyCheck(key:String, status:FlxInputState):Bool
	{
		if (key == null || key == "" || normalizeKeyName(key) == "ANY")
		{
			return FlxG.keys.checkStatus(FlxKey.ANY, status);
		}
		var code:FlxKey = FlxKey.fromString(normalizeKeyName(key));
		if (code == FlxKey.NONE) return false;
		return FlxG.keys.checkStatus(code, status);
	}

	public function keyPressed(key:String):Bool
	{
		return keyCheck(key, FlxInputState.PRESSED);
	}

	public function keyJustPressed(key:String):Bool
	{
		return keyCheck(key, FlxInputState.JUST_PRESSED);
	}

	public function keyJustReleased(key:String):Bool
	{
		return keyCheck(key, FlxInputState.JUST_RELEASED);
	}

	public function mousePressed():Bool
	{
		return FlxG.mouse.pressed;
	}

	public function mouseJustPressed():Bool
	{
		return FlxG.mouse.justPressed;
	}

	public function mouseX():Float
	{
		return FlxG.mouse.x;
	}

	public function mouseY():Float
	{
		return FlxG.mouse.y;
	}

	// ---- Helpers -------------------------------------------------------------

	public function elapsedTime():Float
	{
		return elapsed;
	}

	public function deltaTimeValue():Float
	{
		return deltaTime;
	}

	public static function normalizeValue(value:Dynamic):Dynamic
	{
		if (value == null) return 0;
		if (Std.isOfType(value, Bool) || Std.isOfType(value, String)) return value;
		if (Std.isOfType(value, Float) || Std.isOfType(value, Int)) return value * 1.0;
		return Std.string(value);
	}

	public static function valueToFloat(value:Dynamic):Float
	{
		if (value == null) return 0;
		if (Std.isOfType(value, Bool)) return (cast value : Bool) ? 1 : 0;
		if (Std.isOfType(value, String))
		{
			var f = Std.parseFloat(cast(value, String));
			return Math.isNaN(f) ? 0 : f;
		}
		return value * 1.0;
	}

	public static function valueToBool(value:Dynamic):Bool
	{
		if (value == null) return false;
		if (Std.isOfType(value, Bool)) return value == true;
		if (Std.isOfType(value, String)) return cast(value, String) != "";
		return valueToFloat(value) != 0;
	}

	public static function valueToString(value:Dynamic):String
	{
		if (value == null) return "";
		if (Std.isOfType(value, Bool)) return (cast value : Bool) ? "true" : "false";
		if (Std.isOfType(value, Float))
		{
			var f:Float = cast value;
			if (Math.isNaN(f) || !Math.isFinite(f)) return "0";
			if (f == Math.ffloor(f) && Math.abs(f) < 1e15) return Std.string(Std.int(f));
			return Std.string(f);
		}
		return Std.string(value);
	}
}
