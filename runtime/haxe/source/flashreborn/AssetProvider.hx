package flashreborn;

import openfl.display.BitmapData;
import openfl.media.Sound;
import openfl.utils.AssetType;
import openfl.utils.Assets;

// Resolves project asset paths (relative to the project asset root, e.g. "images/hero.png")
// to bitmaps and sounds. Exported projects embed assets under <assetBase><path>; native
// builds can also read files from a filesystem asset root (the .fbr sibling .assets folder).
class AssetProvider
{
	public var assetBase:String;
	public var nativeBase:String = null;

	var bitmapCache:Map<String, BitmapData> = new Map();
	var soundCache:Map<String, Sound> = new Map();
	var missingLogged:Map<String, Bool> = new Map();
	public var runtime:Runtime = null;
	var baseCandidates:Array<String> = [];

	public function new(assetBase:String = "project/assets/", nativeBase:String = null)
	{
		this.assetBase = assetBase;
		this.nativeBase = nativeBase;
	}

	function baseList():Array<String>
	{
		if (baseCandidates.length > 0) return baseCandidates;
		for (prefix in [assetBase, "assets/project/assets/", "project/assets/", "assets/"])
		{
			if (prefix == null || prefix == "") continue;
			if (baseCandidates.indexOf(prefix) < 0) baseCandidates.push(prefix);
		}
		return baseCandidates;
	}

	public function setRuntime(rt:Runtime):Void
	{
		runtime = rt;
	}

	public function getBitmapData(assetPath:String):BitmapData
	{
		if (assetPath == null || assetPath == "") return null;
		if (bitmapCache.exists(assetPath)) return bitmapCache.get(assetPath);

		var result:BitmapData = null;
		#if (cpp || neko || hl)
		if (nativeBase != null)
		{
			var full = joinPath(nativeBase, assetPath);
			if (sys.FileSystem.exists(full))
			{
				try
				{
					result = BitmapData.fromFile(full);
				}
				catch (e:Dynamic)
				{
					result = null;
				}
			}
		}
		#end
		if (result == null)
		{
			for (prefix in baseList())
			{
				var id = prefix + assetPath;
				try
				{
					if (Assets.exists(id, AssetType.IMAGE))
					{
						result = Assets.getBitmapData(id);
						if (result != null) break;
					}
				}
				catch (e:Dynamic)
				{
					result = null;
				}
			}
		}
		if (result != null)
		{
			bitmapCache.set(assetPath, result);
		}
		else if (!missingLogged.exists(assetPath))
		{
			missingLogged.set(assetPath, true);
			if (runtime != null) runtime.log("Missing bitmap asset: " + assetPath);
		}
		return result;
	}

	public function getSound(assetPath:String):Sound
	{
		if (assetPath == null || assetPath == "") return null;
		if (soundCache.exists(assetPath)) return soundCache.get(assetPath);
		var result:Sound = null;
		for (prefix in baseList())
		{
			var id = prefix + assetPath;
			try
			{
				if (Assets.exists(id, AssetType.SOUND))
				{
					result = Assets.getSound(id);
					if (result != null) break;
				}
			}
			catch (e:Dynamic)
			{
				result = null;
			}
		}
		if (result != null) soundCache.set(assetPath, result);
		else if (!missingLogged.exists("sound:" + assetPath))
		{
			missingLogged.set("sound:" + assetPath, true);
			if (runtime != null) runtime.log("Missing sound asset: " + assetPath);
		}
		return result;
	}

	public static function joinPath(a:String, b:String):String
	{
		if (a == null || a == "") return b;
		var last = a.charAt(a.length - 1);
		if (last == "/" || last == "\\") return a + b;
		return a + "/" + b;
	}
}
