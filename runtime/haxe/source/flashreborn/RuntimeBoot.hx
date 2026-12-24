package flashreborn;

import flashreborn.Types.ProjectData;
import openfl.utils.AssetType;
import openfl.utils.Assets;

// Loads project.fbr from the embedded asset library. Exported projects place it at
// assets/project/project.fbr next to assets/project/assets/**.
class RuntimeBoot
{
	public static var lastError:String = "";

	static var cached:ProjectData = null;
	static var cachedLoaded:Bool = false;

	public static function projectPathCandidates():Array<String>
	{
		return ["assets/project/project.fbr", "project/project.fbr", "assets/project.fbr"];
	}

	public static function loadProject():ProjectData
	{
		if (cachedLoaded) return cached;
		cachedLoaded = true;
		cached = null;
		lastError = "";
		var tried = 0;
		for (path in projectPathCandidates())
		{
			var text:String = null;
			try
			{
				if (Assets.exists(path, AssetType.TEXT)) text = Assets.getText(path);
			}
			catch (e:Dynamic)
			{
				text = null;
			}
			if (text == null || text == "") continue;
			tried++;
			try
			{
				cached = ProjectData.parse(text, function(m) trace("[FlashReborn] " + m));
				return cached;
			}
			catch (e:Dynamic)
			{
				lastError = "Failed to parse " + path + ": " + Std.string(e);
				trace("[FlashReborn] " + lastError);
			}
		}
		if (lastError == "")
		{
			lastError = "No project.fbr found in the exported assets (tried " + projectPathCandidates().join(", ") + ").";
		}
		return null;
	}
}
