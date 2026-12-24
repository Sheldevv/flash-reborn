package flashreborn;

import haxe.Json;

typedef Rgba = { r:Float, g:Float, b:Float, a:Float };

class ColorUtil
{
	static function hexDigit(code:Int):Int
	{
		if (code >= 48 && code <= 57) return code - 48;
		if (code >= 97 && code <= 102) return code - 87;
		if (code >= 65 && code <= 70) return code - 55;
		return -1;
	}

	static function fromInt(rgb:Int, alpha:Float = 1.0):Rgba
	{
		return {
			r: ((rgb >> 16) & 0xFF) / 255.0,
			g: ((rgb >> 8) & 0xFF) / 255.0,
			b: (rgb & 0xFF) / 255.0,
			a: alpha
		};
	}

	public static function parse(hex:String, fallback:Int = 0x4A90D9):Rgba
	{
		if (hex == null) hex = "";
		var s = hex;
		if (s.length > 0 && s.charAt(0) == "#") s = s.substr(1);
		var valid = s.length == 3 || s.length == 4 || s.length == 6 || s.length == 8;
		if (valid)
		{
			for (i in 0...s.length)
			{
				if (hexDigit(s.charCodeAt(i)) < 0) valid = false;
			}
		}
		if (!valid) return fromInt(fallback);
		if (s.length == 3 || s.length == 4)
		{
			var r = hexDigit(s.charCodeAt(0)) * 17;
			var g = hexDigit(s.charCodeAt(1)) * 17;
			var b = hexDigit(s.charCodeAt(2)) * 17;
			var a = s.length == 4 ? hexDigit(s.charCodeAt(3)) * 17 / 255.0 : 1.0;
			return { r: r / 255.0, g: g / 255.0, b: b / 255.0, a: a };
		}
		var r = hexDigit(s.charCodeAt(0)) * 16 + hexDigit(s.charCodeAt(1));
		var g = hexDigit(s.charCodeAt(2)) * 16 + hexDigit(s.charCodeAt(3));
		var b = hexDigit(s.charCodeAt(4)) * 16 + hexDigit(s.charCodeAt(5));
		var a = s.length == 8 ? (hexDigit(s.charCodeAt(6)) * 16 + hexDigit(s.charCodeAt(7))) / 255.0 : 1.0;
		return { r: r / 255.0, g: g / 255.0, b: b / 255.0, a: a };
	}

	public static inline function clone(c:Rgba):Rgba
	{
		return { r: c.r, g: c.g, b: c.b, a: c.a };
	}

	static function byte(v:Float):Int
	{
		var i = Math.round(v * 255.0);
		return i < 0 ? 0 : (i > 255 ? 255 : i);
	}

	public static function toInt(c:Rgba):Int
	{
		return (byte(c.r) << 16) | (byte(c.g) << 8) | byte(c.b);
	}

	public static function lerp(a:Rgba, b:Rgba, t:Float):Rgba
	{
		return {
			r: a.r + (b.r - a.r) * t,
			g: a.g + (b.g - a.g) * t,
			b: a.b + (b.b - a.b) * t,
			a: a.a + (b.a - a.a) * t
		};
	}
}

class TransformData
{
	public var x:Float = 0;
	public var y:Float = 0;
	public var rotation:Float = 0;
	public var scaleX:Float = 1;
	public var scaleY:Float = 1;
	public var alpha:Float = 1;

	public function new() {}

	public function clone():TransformData
	{
		var t = new TransformData();
		t.x = x;
		t.y = y;
		t.rotation = rotation;
		t.scaleX = scaleX;
		t.scaleY = scaleY;
		t.alpha = alpha;
		return t;
	}
}

class PathNodeData
{
	public var x:Float = 0;
	public var y:Float = 0;
	public var inX:Float = 0;
	public var inY:Float = 0;
	public var outX:Float = 0;
	public var outY:Float = 0;
	public var hasIn:Bool = false;
	public var hasOut:Bool = false;

	public function new() {}
}

class SubPathData
{
	public var nodes:Array<PathNodeData> = [];
	public var closed:Bool = false;

	public function new() {}
}

class VectorPathData
{
	public var subpaths:Array<SubPathData> = [];

	public function new() {}
}

class FillData
{
	public var type:String = "solid"; // none | solid | linearGradient | radialGradient
	public var color:Rgba = { r: 0.29, g: 0.56, b: 0.85, a: 1.0 };
	public var color2:Rgba = { r: 0.12, g: 0.31, b: 0.47, a: 1.0 };
	public var angle:Float = 45;

	public function new() {}
}

class StrokeData
{
	public var enabled:Bool = true;
	public var color:Rgba = { r: 0.11, g: 0.11, b: 0.11, a: 1.0 };
	public var width:Float = 1;
	public var cap:String = "round";
	public var join:String = "round";

	public function new() {}
}

class TextData
{
	public var content:String = "Text";
	public var fontFamily:String = "DejaVu Sans";
	public var fontSize:Float = 24;
	public var bold:Bool = false;
	public var italic:Bool = false;
	public var align:String = "left";
	public var color:Rgba = { r: 0.91, g: 0.91, b: 0.91, a: 1.0 };
	public var letterSpacing:Float = 0;
	public var boxWidth:Float = 200;
	public var boxHeight:Float = 60;

	public function new() {}

	public function clone():TextData
	{
		var t = new TextData();
		t.content = content;
		t.fontFamily = fontFamily;
		t.fontSize = fontSize;
		t.bold = bold;
		t.italic = italic;
		t.align = align;
		t.color = ColorUtil.clone(color);
		t.letterSpacing = letterSpacing;
		t.boxWidth = boxWidth;
		t.boxHeight = boxHeight;
		return t;
	}
}

class TweenData
{
	public var type:String = "none"; // none | motion
	public var easing:String = "easeInOut"; // linear | easeIn | easeOut | easeInOut | custom
	public var curve:Array<Float> = null; // [x1, y1, x2, y2] for custom easing

	public function new() {}

	public function clone():TweenData
	{
		var t = new TweenData();
		t.type = type;
		t.easing = easing;
		t.curve = curve == null ? null : curve.copy();
		return t;
	}
}

class ObjectData
{
	public var id:String = "";
	public var name:String = "Object";
	public var type:String = "shape"; // shape | text | bitmap | instance | group
	public var transform:TransformData = new TransformData();
	public var locked:Bool = false;

	// shape
	public var paths:Array<VectorPathData> = [];
	public var fill:FillData = new FillData();
	public var stroke:StrokeData = new StrokeData();

	// text
	public var text:TextData = new TextData();

	// bitmap / instance fallback sizes
	public var assetId:String = "";
	public var width:Float = 0;
	public var height:Float = 0;

	// instance
	public var symbolId:String = "";
	public var instanceName:String = "";

	// group
	public var children:Array<ObjectData> = [];

	public function new() {}

	public function clone():ObjectData
	{
		var o = new ObjectData();
		o.id = id;
		o.name = name;
		o.type = type;
		o.transform = transform.clone();
		o.locked = locked;
		o.paths = [];
		for (p in paths)
		{
			var np = new VectorPathData();
			for (s in p.subpaths)
			{
				var ns = new SubPathData();
				ns.closed = s.closed;
				for (n in s.nodes)
				{
					var nn = new PathNodeData();
					nn.x = n.x;
					nn.y = n.y;
					nn.inX = n.inX;
					nn.inY = n.inY;
					nn.outX = n.outX;
					nn.outY = n.outY;
					nn.hasIn = n.hasIn;
					nn.hasOut = n.hasOut;
					ns.nodes.push(nn);
				}
				np.subpaths.push(ns);
			}
			o.paths.push(np);
		}
		var nf = new FillData();
		nf.type = fill.type;
		nf.color = ColorUtil.clone(fill.color);
		nf.color2 = ColorUtil.clone(fill.color2);
		nf.angle = fill.angle;
		o.fill = nf;
		var ns = new StrokeData();
		ns.enabled = stroke.enabled;
		ns.color = ColorUtil.clone(stroke.color);
		ns.width = stroke.width;
		ns.cap = stroke.cap;
		ns.join = stroke.join;
		o.stroke = ns;
		o.text = text.clone();
		o.assetId = assetId;
		o.width = width;
		o.height = height;
		o.symbolId = symbolId;
		o.instanceName = instanceName;
		for (c in children) o.children.push(c.clone());
		return o;
	}

	// Signature of everything that affects a rasterized/visual appearance (transform excluded).
	public function appearanceSignature():String
	{
		var b = new StringBuf();
		var a = function(v:String):Void { b.add(v); };
		a(type);
		switch (type)
		{
			case "shape":
				a("|f:"); a(fill.type); a(":"); a(Std.string(ColorUtil.toInt(fill.color))); a(":"); a(Std.string(fill.color.a));
				a(":"); a(Std.string(ColorUtil.toInt(fill.color2))); a(":"); a(Std.string(fill.angle));
				a("|s:"); a(stroke.enabled ? "1" : "0"); a(":"); a(Std.string(ColorUtil.toInt(stroke.color))); a(":");
				a(Std.string(stroke.color.a)); a(":"); a(Std.string(stroke.width)); a(":"); a(stroke.cap); a(":"); a(stroke.join);
				for (p in paths)
				{
					for (sp in p.subpaths)
					{
						a("|sp"); a(sp.closed ? "c" : "o");
						for (n in sp.nodes)
						{
							a(";"); a(Std.string(n.x)); a(","); a(Std.string(n.y));
							if (n.hasIn) { a("i"); a(Std.string(n.inX)); a(","); a(Std.string(n.inY)); }
							if (n.hasOut) { a("o"); a(Std.string(n.outX)); a(","); a(Std.string(n.outY)); }
						}
					}
				}
			case "text":
				a("|t:"); a(text.content); a(":"); a(text.fontFamily); a(":"); a(Std.string(text.fontSize)); a(":");
				a(text.bold ? "b" : ""); a(text.italic ? "i" : ""); a(":"); a(text.align); a(":");
				a(Std.string(ColorUtil.toInt(text.color))); a(":"); a(Std.string(text.color.a)); a(":");
				a(Std.string(text.letterSpacing)); a(":"); a(Std.string(text.boxWidth)); a(":"); a(Std.string(text.boxHeight));
			case "bitmap":
				a("|b:"); a(assetId); a(":"); a(Std.string(width)); a(":"); a(Std.string(height));
			default:
		}
		return b.toString();
	}
}

class FrameSpanData
{
	public var start:Int = 0;
	public var length:Int = 1;
	public var label:String = "";
	public var objects:Array<ObjectData> = [];
	public var tween:TweenData = new TweenData();

	public function new() {}

	public function end():Int return start + length;
	public function contains(frame:Int):Bool return frame >= start && frame < start + length;
}

class LayerData
{
	public var id:String = "";
	public var name:String = "Layer";
	public var visible:Bool = true;
	public var locked:Bool = false;
	public var spans:Array<FrameSpanData> = [];

	public function new() {}
}

class SymbolData
{
	public var id:String = "";
	public var name:String = "Symbol";
	public var type:String = "graphic"; // graphic | movieClip | button
	public var width:Float = 100;
	public var height:Float = 100;
	public var layers:Array<LayerData> = [];

	public function new() {}
}

class SceneData
{
	public var id:String = "";
	public var name:String = "Scene";
	public var width:Float = 550;
	public var height:Float = 400;
	public var background:Rgba = { r: 1.0, g: 1.0, b: 1.0, a: 1.0 };
	public var layers:Array<LayerData> = [];
	public var scriptId:String = "";

	public function new() {}
}

class AssetData
{
	public var id:String = "";
	public var name:String = "";
	public var type:String = "image";
	public var path:String = "";
	public var width:Float = 0;
	public var height:Float = 0;
	public var duration:Float = 0;

	public function new() {}
}

class ScriptData
{
	public var id:String = "";
	public var name:String = "";
	public var language:String = "haxe";
	public var source:String = "";
	public var targetObjectId:String = "";
	public var sceneId:String = "";

	public function new() {}
}

class ProjectData
{
	public var schemaVersion:Int = 1;
	public var name:String = "Untitled";
	public var frameRate:Float = 24;
	public var scenes:Array<SceneData> = [];
	public var symbols:Array<SymbolData> = [];
	public var assets:Array<AssetData> = [];
	public var scripts:Array<ScriptData> = [];
	public var visualScriptCount:Int = 0;
	public var entrySceneId:String = "";
	public var runtimeWidth:Float = 0;
	public var runtimeHeight:Float = 0;
	public var windowTitle:String = "";

	public var scenesById:Map<String, SceneData> = new Map();
	public var symbolsById:Map<String, SymbolData> = new Map();
	public var assetsById:Map<String, AssetData> = new Map();

	public function new() {}

	public function entrySceneIndex():Int
	{
		for (i in 0...scenes.length)
		{
			if (scenes[i].id == entrySceneId) return i;
		}
		return 0;
	}

	public function findSymbol(idOrName:String):SymbolData
	{
		if (idOrName == null || idOrName == "") return null;
		if (symbolsById.exists(idOrName)) return symbolsById.get(idOrName);
		for (s in symbols)
		{
			if (s.name == idOrName) return s;
		}
		return null;
	}

	public function findAsset(idOrName:String):AssetData
	{
		if (idOrName == null || idOrName == "") return null;
		if (assetsById.exists(idOrName)) return assetsById.get(idOrName);
		for (a in assets)
		{
			if (a.name == idOrName) return a;
		}
		return null;
	}

	public function findSceneIndex(nameOrId:String):Int
	{
		for (i in 0...scenes.length)
		{
			if (scenes[i].id == nameOrId || scenes[i].name == nameOrId) return i;
		}
		return -1;
	}

	static function findObjectNameInList(objects:Array<ObjectData>, id:String):String
	{
		for (o in objects)
		{
			if (o.id == id) return o.name;
			var nested = findObjectNameInList(o.children, id);
			if (nested != null) return nested;
		}
		return null;
	}

	static function findObjectNameInLayers(layers:Array<LayerData>, id:String):String
	{
		for (layer in layers)
		{
			for (span in layer.spans)
			{
				var found = findObjectNameInList(span.objects, id);
				if (found != null) return found;
			}
		}
		return null;
	}

	public function findObjectNameById(id:String):String
	{
		if (id == null || id == "") return null;
		for (scene in scenes)
		{
			var found = findObjectNameInLayers(scene.layers, id);
			if (found != null) return found;
		}
		for (symbol in symbols)
		{
			var found = findObjectNameInLayers(symbol.layers, id);
			if (found != null) return found;
		}
		return null;
	}

	// Optional template lookup used by spawnObject: first keyframe objects of a scene.
	public function findObjectTemplate(name:String):ObjectData
	{
		for (scene in scenes)
		{
			for (layer in scene.layers)
			{
				for (span in layer.spans)
				{
					for (o in span.objects)
					{
						if (o.name == name || (o.instanceName != null && o.instanceName == name)) return o;
					}
				}
			}
		}
		return null;
	}

	public static function parse(text:String, ?log:String->Void):ProjectData
	{
		var p = new ProjectData();
		var root:Dynamic = Json.parse(text);
		if (root == null) throw "project JSON is empty";
		p.schemaVersion = Std.int(J.num(root, "schemaVersion", 1));
		if (p.schemaVersion > 1)
		{
			if (log != null) log("Warning: project schema " + p.schemaVersion + " is newer than this runtime (1); loading with best effort");
		}
		var meta = J.obj(root, "meta");
		p.name = J.str(meta, "name", "Untitled");
		p.frameRate = J.num(root, "frameRate", 24);
		if (p.frameRate <= 0) p.frameRate = 24;
		var runtime = J.obj(root, "runtime");
		p.entrySceneId = J.str(runtime, "entrySceneId", "");
		p.runtimeWidth = J.num(runtime, "viewportWidth", 0);
		p.runtimeHeight = J.num(runtime, "viewportHeight", 0);
		p.windowTitle = J.str(runtime, "windowTitle", "");

		for (sd in J.arr(root, "scenes"))
		{
			var scene = new SceneData();
			scene.id = J.str(sd, "id", "");
			scene.name = J.str(sd, "name", "Scene");
			scene.width = J.num(sd, "width", 550);
			scene.height = J.num(sd, "height", 400);
			scene.background = ColorUtil.parse(J.str(sd, "background", "#ffffff"), 0xFFFFFF);
			scene.scriptId = J.str(sd, "scriptId", "");
			scene.layers = parseLayers(J.arr(sd, "layers"));
			p.scenes.push(scene);
			if (scene.id != "") p.scenesById.set(scene.id, scene);
		}

		for (sd in J.arr(root, "symbols"))
		{
			var symbol = new SymbolData();
			symbol.id = J.str(sd, "id", "");
			symbol.name = J.str(sd, "name", "Symbol");
			symbol.type = J.str(sd, "type", "graphic");
			symbol.width = J.num(sd, "width", 100);
			symbol.height = J.num(sd, "height", 100);
			symbol.layers = parseLayers(J.arr(sd, "layers"));
			p.symbols.push(symbol);
			if (symbol.id != "") p.symbolsById.set(symbol.id, symbol);
		}

		for (ad in J.arr(root, "assets"))
		{
			var asset = new AssetData();
			asset.id = J.str(ad, "id", "");
			asset.name = J.str(ad, "name", "Asset");
			asset.type = J.str(ad, "type", "image");
			asset.path = J.str(ad, "path", "");
			asset.width = J.num(ad, "width", 0);
			asset.height = J.num(ad, "height", 0);
			asset.duration = J.num(ad, "duration", 0);
			p.assets.push(asset);
			if (asset.id != "") p.assetsById.set(asset.id, asset);
		}

		for (sd in J.arr(root, "scripts"))
		{
			var script = new ScriptData();
			script.id = J.str(sd, "id", "");
			script.name = J.str(sd, "name", "Script");
			script.language = J.str(sd, "language", "haxe");
			script.source = J.str(sd, "source", "");
			script.targetObjectId = J.str(sd, "targetObjectId", "");
			script.sceneId = J.str(sd, "sceneId", "");
			p.scripts.push(script);
		}
		p.visualScriptCount = J.arr(root, "visualScripts").length;
		if (p.scenes.length == 0) throw "project has no scenes";
		if (p.entrySceneId == "" || p.findSceneIndex(p.entrySceneId) < 0) p.entrySceneId = p.scenes[0].id;
		return p;
	}

	static function parseLayers(list:Array<Dynamic>):Array<LayerData>
	{
		var layers:Array<LayerData> = [];
		for (ld in list)
		{
			var layer = new LayerData();
			layer.id = J.str(ld, "id", "");
			layer.name = J.str(ld, "name", "Layer");
			layer.visible = J.bool(ld, "visible", true);
			layer.locked = J.bool(ld, "locked", false);
			for (sp in J.arr(ld, "spans"))
			{
				var span = new FrameSpanData();
				span.start = Std.int(J.num(sp, "start", 0));
				span.length = Std.int(J.num(sp, "length", 1));
				if (span.length < 1) span.length = 1;
				span.label = J.str(sp, "label", "");
				var tw = J.obj(sp, "tween");
				span.tween.type = J.str(tw, "type", "none");
				span.tween.easing = J.str(tw, "easing", "easeInOut");
				var curve = J.arr(tw, "curve");
				if (curve.length == 4)
				{
					span.tween.curve = [curve[0] * 1.0, curve[1] * 1.0, curve[2] * 1.0, curve[3] * 1.0];
				}
				for (od in J.arr(sp, "objects")) span.objects.push(parseObject(od));
				layer.spans.push(span);
			}
			layers.push(layer);
		}
		return layers;
	}

	static function parseTransform(d:Dynamic):TransformData
	{
		var t = new TransformData();
		t.x = J.num(d, "x", 0);
		t.y = J.num(d, "y", 0);
		t.rotation = J.num(d, "rotation", 0);
		t.scaleX = J.num(d, "scaleX", 1);
		t.scaleY = J.num(d, "scaleY", 1);
		t.alpha = J.num(d, "alpha", 1);
		return t;
	}

	static function parseObject(od:Dynamic):ObjectData
	{
		var o = new ObjectData();
		o.id = J.str(od, "id", "");
		o.name = J.str(od, "name", "Object");
		o.type = J.str(od, "type", "shape");
		o.transform = parseTransform(J.obj(od, "transform"));
		o.locked = J.bool(od, "locked", false);
		switch (o.type)
		{
			case "shape":
				for (pd in J.arr(od, "paths"))
				{
					var path = new VectorPathData();
					for (sd in J.arr(pd, "subpaths"))
					{
						var sub = new SubPathData();
						sub.closed = J.bool(sd, "closed", false);
						for (nd in J.arr(sd, "nodes"))
						{
							var n = new PathNodeData();
							n.x = J.num(nd, "x", 0);
							n.y = J.num(nd, "y", 0);
							n.hasIn = J.get(nd, "inX") != null || J.get(nd, "inY") != null;
							n.hasOut = J.get(nd, "outX") != null || J.get(nd, "outY") != null;
							n.inX = J.num(nd, "inX", n.x);
							n.inY = J.num(nd, "inY", n.y);
							n.outX = J.num(nd, "outX", n.x);
							n.outY = J.num(nd, "outY", n.y);
							sub.nodes.push(n);
						}
						path.subpaths.push(sub);
					}
					o.paths.push(path);
				}
				var fd = J.obj(od, "fill");
				o.fill.type = J.str(fd, "type", "solid");
				o.fill.color = ColorUtil.parse(J.str(fd, "color", "#4a90d9"));
				o.fill.color2 = ColorUtil.parse(J.str(fd, "color2", "#1f4e79"));
				o.fill.angle = J.num(fd, "angle", 45);
				var sd2 = J.obj(od, "stroke");
				o.stroke.enabled = J.bool(sd2, "enabled", true);
				o.stroke.color = ColorUtil.parse(J.str(sd2, "color", "#1c1c1c"));
				o.stroke.width = J.num(sd2, "width", 1);
				o.stroke.cap = J.str(sd2, "cap", "round");
				o.stroke.join = J.str(sd2, "join", "round");
			case "text":
				var td = J.obj(od, "text");
				o.text.content = J.str(td, "content", "Text");
				o.text.fontFamily = J.str(td, "fontFamily", "DejaVu Sans");
				o.text.fontSize = J.num(td, "fontSize", 24);
				o.text.bold = J.bool(td, "bold", false);
				o.text.italic = J.bool(td, "italic", false);
				o.text.align = J.str(td, "align", "left");
				o.text.color = ColorUtil.parse(J.str(td, "color", "#e8e8e8"));
				o.text.letterSpacing = J.num(td, "letterSpacing", 0);
				o.text.boxWidth = J.num(td, "boxWidth", 200);
				o.text.boxHeight = J.num(td, "boxHeight", 60);
			case "bitmap":
				o.assetId = J.str(od, "assetId", "");
				o.width = J.num(od, "width", 0);
				o.height = J.num(od, "height", 0);
			case "instance":
				o.symbolId = J.str(od, "symbolId", "");
				o.instanceName = J.str(od, "instanceName", "");
				o.width = J.num(od, "width", 0);
				o.height = J.num(od, "height", 0);
			case "group":
				for (cd in J.arr(od, "children")) o.children.push(parseObject(cd));
			default:
		}
		return o;
	}
}

private class J
{
	public static function get(d:Dynamic, key:String):Dynamic
	{
		if (d == null) return null;
		return Reflect.field(d, key);
	}

	public static function str(d:Dynamic, key:String, def:String = ""):String
	{
		var v = get(d, key);
		if (v == null) return def;
		return Std.string(v);
	}

	public static function num(d:Dynamic, key:String, def:Float = 0.0):Float
	{
		var v = get(d, key);
		if (v == null) return def;
		if (Std.isOfType(v, Float) || Std.isOfType(v, Int)) return v * 1.0;
		return def;
	}

	public static function bool(d:Dynamic, key:String, def:Bool = false):Bool
	{
		var v = get(d, key);
		if (v == null) return def;
		return v == true;
	}

	public static function arr(d:Dynamic, key:String):Array<Dynamic>
	{
		var v = get(d, key);
		if (v == null) return [];
		if (Std.isOfType(v, Array)) return cast v;
		return [];
	}

	public static function obj(d:Dynamic, key:String):Dynamic
	{
		return get(d, key);
	}
}
