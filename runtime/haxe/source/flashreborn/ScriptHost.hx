package flashreborn;

import flashreborn.Types.ScriptData;

// Owns the Haxe script instances registered by flashreborn.generated.ScriptRegistry,
// binds project metadata (name, target object, scene scope), and dispatches lifecycle
// calls with error isolation.
class ScriptHost
{
	public var runtime:Runtime;
	var entries:Map<String, Script> = new Map();
	var order:Array<Script> = [];
	var running:Map<String, Bool> = new Map();

	public function new(runtime:Runtime)
	{
		this.runtime = runtime;
	}

	// Called by generated registries: host.add("script_1a2b3c4d", new project.scripts.Script_script_1a2b3c4d());
	public function add(id:String, instance:Script, ?displayName:String, ?selfName:String):Void
	{
		if (instance == null) return;
		if (id == null || id == "") id = "script_" + order.length;
		instance.id = id;
		instance.name = displayName != null ? displayName : id;
		instance.self = selfName != null ? selfName : "";
		instance.runtime = runtime;
		if (entries.exists(id))
		{
			var old = entries.get(id);
			order.remove(old);
		}
		entries.set(id, instance);
		order.push(instance);
	}

	// Binds metadata from project.scripts[] where ids match. Metadata wins over defaults.
	public function bindMetadata():Void
	{
		for (meta in runtime.project.scripts)
		{
			if (meta.language != "haxe") continue;
			var s = entries.get(meta.id);
			if (s == null) continue;
			applyMetadata(s, meta);
		}
	}

	public function applyMetadata(s:Script, meta:ScriptData):Void
	{
		if (meta.name != null && meta.name != "") s.name = meta.name;
		s.sceneId = meta.sceneId != null ? meta.sceneId : "";
		var targetName = runtime.project.findObjectNameById(meta.targetObjectId);
		if (targetName != null && targetName != "") s.self = targetName;
	}

	public function registeredCount():Int
	{
		return order.length;
	}

	public function registeredIds():Array<String>
	{
		var ids:Array<String> = [];
		for (s in order) ids.push(s.id);
		return ids;
	}

	function isActive(s:Script, sceneId:String):Bool
	{
		return s.sceneId == null || s.sceneId == "" || s.sceneId == sceneId;
	}

	public function startForScene(sceneId:String):Void
	{
		for (s in order)
		{
			if (running.exists(s.id) || !isActive(s, sceneId)) continue;
			running.set(s.id, true);
			safeCall(s, "onStart", function() s.onStart());
		}
	}

	public function stopForScene(sceneId:String):Void
	{
		for (s in order)
		{
			if (!running.exists(s.id)) continue;
			if (s.sceneId != sceneId) continue;
			running.remove(s.id);
			safeCall(s, "onDestroy", function() s.onDestroy());
		}
	}

	public function stopAll():Void
	{
		for (s in order)
		{
			if (!running.exists(s.id)) continue;
			running.remove(s.id);
			safeCall(s, "onDestroy", function() s.onDestroy());
		}
	}

	public function update(dt:Float, sceneId:String):Void
	{
		for (s in order)
		{
			if (!running.exists(s.id) || !isActive(s, sceneId)) continue;
			safeCall(s, "onUpdate", function() s.onUpdate(dt));
		}
	}

	public function onMessage(message:String, payload:String, sceneId:String):Void
	{
		for (s in order)
		{
			if (!running.exists(s.id) || !isActive(s, sceneId)) continue;
			safeCall(s, "onMessage", function() s.onMessage(message, payload));
		}
	}

	function safeCall(s:Script, what:String, fn:Void->Void):Void
	{
		try
		{
			fn();
		}
		catch (e:Dynamic)
		{
			runtime.log("Script error [" + s.name + "] " + what + ": " + Std.string(e));
		}
	}
}
