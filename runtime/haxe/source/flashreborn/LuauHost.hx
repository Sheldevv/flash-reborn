package flashreborn;

import flashreborn.Types.ScriptData;

// Luau script host. Luau sources are stored in the project, edited in Studio with
// syntax highlighting and exported as luau/scripts/<id>.luau. Runtime execution via
// hxluau is not implemented yet; this host reports the limitation once per run so
// Luau projects do not fail silently. hxluau only supports cpp targets, so HTML5
// builds can never run Luau scripts.
class LuauHost
{
	public var runtime:Runtime;
	public var scripts:Array<ScriptData> = [];

	public function new(runtime:Runtime)
	{
		this.runtime = runtime;
	}

	public function addFromProject():Void
	{
		for (s in runtime.project.scripts)
		{
			if (s.language == "luau") scripts.push(s);
		}
	}

	public function hasScripts():Bool
	{
		return scripts.length > 0;
	}

	public function count():Int
	{
		return scripts.length;
	}

	public function reportUnavailable():Void
	{
		if (scripts.length == 0) return;
		runtime.log("Luau: " + scripts.length + " script(s) found. Luau execution through hxluau is not implemented in this runtime build; use Haxe scripts or visual scripts for playback.");
	}
}
