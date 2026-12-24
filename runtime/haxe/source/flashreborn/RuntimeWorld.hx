package flashreborn;

import flixel.FlxG;
import flixel.FlxSprite;
import flixel.graphics.FlxGraphic;
import flixel.group.FlxGroup.FlxTypedGroup;
import flixel.text.FlxText;
import flixel.text.FlxText.FlxTextAlign;
import flixel.text.FlxText.FlxTextBorderStyle;
import flixel.util.FlxColor;
import flashreborn.Types.ColorUtil;
import flashreborn.Types.FrameSpanData;
import flashreborn.Types.LayerData;
import flashreborn.Types.ObjectData;
import flashreborn.Types.SceneData;
import flashreborn.Types.SymbolData;
import flashreborn.Types.TweenData;
import flashreborn.Types.TransformData;
import openfl.display.BitmapData;

typedef Aabb = { x0:Float, y0:Float, x1:Float, y1:Float };

// Owns the live scene graph and its FlxSprite visuals. It evaluates frame spans and
// tweens each frame, composes transforms, advances MovieClip symbols, and exposes
// object property access and collision queries to the runtime API.
class RuntimeWorld
{
	public var runtime:Runtime;
	public var visuals:FlxTypedGroup<FlxSprite>;
	public var scene:SceneData = null;
	public var sceneIndex:Int = -1;
	public var frame:Int = 0;
	public var frameFloat:Float = 0;
	public var root:Array<SceneObject> = [];
	public var spawned:Array<SceneObject> = [];

	var rootByKey:Map<String, SceneObject> = new Map();
	var spawnCounter:Int = 0;

	public function new(runtime:Runtime)
	{
		this.runtime = runtime;
		visuals = new FlxTypedGroup<FlxSprite>();
	}

	// ---- Scene lifecycle -----------------------------------------------------

	public function loadScene(index:Int):Void
	{
		clearAll();
		if (runtime.project.scenes.length == 0) return;
		if (index < 0 || index >= runtime.project.scenes.length) index = 0;
		sceneIndex = index;
		scene = runtime.project.scenes[index];
		frame = 0;
		frameFloat = 0;
		syncSceneTimeline();
		updateWorldTransforms();
		updateSymbols(0);
		updateWorldTransforms();
		applyVisuals();
	}

	function clearAll():Void
	{
		for (n in root) removeNode(n);
		for (n in spawned) removeNode(n);
		root = [];
		spawned = [];
		rootByKey = new Map();
		scene = null;
	}

	function removeNode(node:SceneObject):Void
	{
		if (node == null || node.destroyed) return;
		node.destroyed = true;
		for (c in node.children.copy()) removeNode(c);
		node.children = [];
		node.childByKey = new Map();
		destroyVisual(node);
	}

	function destroyVisual(node:SceneObject):Void
	{
		if (node.visual != null)
		{
			visuals.remove(node.visual, true);
			node.visual.destroy();
			node.visual = null;
		}
	}

	// ---- Per-frame update ----------------------------------------------------

	public function update(dt:Float):Void
	{
		if (scene == null) return;
		var total = TimelineEval.totalFrames(scene.layers);
		if (total < 1) total = 1;
		frameFloat += dt * runtime.project.frameRate;
		if (frameFloat >= total)
		{
			frameFloat -= total * Math.floor(frameFloat / total);
		}
		var newFrame = Std.int(frameFloat);
		if (newFrame < 0) newFrame = 0;
		if (newFrame >= total) newFrame = total - 1;

		if (dt != 0)
		{
			var nodes:Array<SceneObject> = [];
			collectNodes(root, nodes);
			collectNodes(spawned, nodes);
			for (n in nodes)
			{
				if (n.destroyed) continue;
				if (n.velocityX != 0) n.local.x += n.velocityX * dt;
				if (n.velocityY != 0) n.local.y += n.velocityY * dt;
			}
		}

		if (newFrame != frame)
		{
			frame = newFrame;
			syncSceneTimeline();
		}

		updateWorldTransforms();
		updateSymbols(dt);
		updateWorldTransforms();
		applyVisuals();
	}

	// ---- Scene timeline ------------------------------------------------------

	function syncSceneTimeline():Void
	{
		if (scene == null) return;
		for (layerIdx in 0...scene.layers.length)
		{
			var layer:LayerData = scene.layers[layerIdx];
			var layerKey = "L" + layerIdx + "#";
			var eval = TimelineEval.evaluateLayer(layer, frame);
			var keep = new Map<String, Bool>();
			for (obj in eval.objects)
			{
				var key = layerKey + obj.id;
				keep.set(key, true);
				var node = rootByKey.get(key);
				if (node == null)
				{
					node = createNode(obj, null, key);
					node.layerVisible = layer.visible;
					node.appliedSpanStart = eval.spanStart;
					node.appliedFrame = frame;
					node.tweened = eval.tweened;
					applyData(node, obj, true, true);
					root.push(node);
					rootByKey.set(key, node);
				}
				else
				{
					node.layerVisible = layer.visible;
					applyTimelineState(node, eval.spanStart, eval.tweened, obj, frame);
				}
			}
			var removed:Array<SceneObject> = [];
			for (key in rootByKey.keys())
			{
				if (StringTools.startsWith(key, layerKey) && !keep.exists(key)) removed.push(rootByKey.get(key));
			}
			for (node in removed)
			{
				rootByKey.remove(node.key);
				root.remove(node);
				removeNode(node);
			}
		}
	}

	function applyTimelineState(node:SceneObject, spanStart:Int, tweened:Bool, obj:ObjectData, frameValue:Int):Void
	{
		var keyframeChanged = node.appliedSpanStart != spanStart || node.appliedFrame < 0;
		if (keyframeChanged)
		{
			node.appliedSpanStart = spanStart;
			applyData(node, obj, true, true);
		}
		else if (tweened && node.appliedFrame != frameValue)
		{
			// Tweened properties update every frame (timeline wins over manual edits, like Flash).
			applyData(node, obj, true, false);
		}
		node.tweened = tweened;
		node.appliedFrame = frameValue;
		if (!node.manualVisible) node.visible = node.layerVisible;
	}

	function applyData(node:SceneObject, obj:ObjectData, applyTransform:Bool, full:Bool):Void
	{
		node.data = obj;
		node.id = obj.id;
		node.name = obj.name;
		node.instanceName = obj.instanceName;
		node.type = obj.type;
		if (applyTransform)
		{
			node.local.x = obj.transform.x;
			node.local.y = obj.transform.y;
			node.local.rotation = obj.transform.rotation;
			node.local.scaleX = obj.transform.scaleX;
			node.local.scaleY = obj.transform.scaleY;
			node.local.alpha = obj.transform.alpha;
		}
		if (!node.manualVisible) node.visible = node.layerVisible;

		switch (obj.type)
		{
			case "group":
				syncGroupChildren(node, obj.children);
			case "instance":
				if (node.symbol == null)
				{
					node.symbol = runtime.project.findSymbol(obj.symbolId);
					if (node.symbol == null)
					{
						if (node.visual == null)
						{
							runtime.logMissingSymbol(obj.symbolId, obj.name);
							var w = obj.width > 0 ? obj.width : 100;
							var h = obj.height > 0 ? obj.height : 100;
							rebuildPlaceholder(node, w, h);
						}
					}
				}
				node.baseWidth = obj.width > 0 ? obj.width : (node.symbol != null ? node.symbol.width : 100);
				node.baseHeight = obj.height > 0 ? obj.height : (node.symbol != null ? node.symbol.height : 100);
			default:
				var sig = obj.appearanceSignature();
				if (node.visual == null || node.contentSignature != sig)
				{
					rebuildLeaf(node, obj, sig);
				}
		}
	}

	function syncGroupChildren(node:SceneObject, childrenData:Array<ObjectData>):Void
	{
		var keep = new Map<String, Bool>();
		for (cd in childrenData)
		{
			var key = cd.id;
			if (key == "") key = "child" + node.children.length;
			keep.set(key, true);
			var child = node.childByKey.get(key);
			if (child == null)
			{
				child = createNode(cd, node, key);
				child.layerVisible = node.layerVisible;
				node.childByKey.set(key, child);
				node.children.push(child);
			}
			child.layerVisible = node.layerVisible;
			applyData(child, cd, true, true);
		}
		var removed:Array<SceneObject> = [];
		for (key in node.childByKey.keys())
		{
			if (!keep.exists(key)) removed.push(node.childByKey.get(key));
		}
		for (child in removed)
		{
			node.childByKey.remove(child.key);
			node.children.remove(child);
			removeNode(child);
		}
	}

	function createNode(obj:ObjectData, parent:SceneObject, key:String):SceneObject
	{
		var n = new SceneObject();
		n.key = key;
		n.id = obj.id;
		n.name = obj.name;
		n.instanceName = obj.instanceName;
		n.type = obj.type;
		n.parent = parent;
		n.data = obj;
		n.layerVisible = true;
		if (obj.type == "instance")
		{
			n.symbol = runtime.project.findSymbol(obj.symbolId);
			var w = obj.width > 0 ? obj.width : (n.symbol != null ? n.symbol.width : 100);
			var h = obj.height > 0 ? obj.height : (n.symbol != null ? n.symbol.height : 100);
			n.baseWidth = w;
			n.baseHeight = h;
			n.boundsMinX = -w * 0.5;
			n.boundsMinY = -h * 0.5;
			n.boundsMaxX = w * 0.5;
			n.boundsMaxY = h * 0.5;
			if (n.symbol == null)
			{
				runtime.logMissingSymbol(obj.symbolId, obj.name);
				rebuildPlaceholder(n, w, h);
			}
		}
		return n;
	}

	// ---- Leaf visuals --------------------------------------------------------

	function rebuildPlaceholder(node:SceneObject, width:Float, height:Float):Void
	{
		destroyVisual(node);
		var w = Std.int(Math.max(2, width > 0 ? width : 100));
		var h = Std.int(Math.max(2, height > 0 ? height : 100));
		var s = new FlxSprite();
		s.makeGraphic(w, h, 0xCC8A4A4A);
		s.origin.set(w * 0.5, h * 0.5);
		s.antialiasing = true;
		s.moves = false;
		node.visual = s;
		node.visualScaleX = 1;
		node.visualScaleY = 1;
		node.boundsMinX = -w * 0.5;
		node.boundsMinY = -h * 0.5;
		node.boundsMaxX = w * 0.5;
		node.boundsMaxY = h * 0.5;
		node.baseWidth = w;
		node.baseHeight = h;
		visuals.add(s);
	}

	function rebuildLeaf(node:SceneObject, obj:ObjectData, sig:String):Void
	{
		destroyVisual(node);
		node.contentSignature = sig;
		switch (obj.type)
		{
			case "shape":
				var r = ShapeRasterizer.rasterizeShape(obj);
				var g = FlxGraphic.fromBitmapData(r.bitmap, true);
				var s = new FlxSprite();
				s.loadGraphic(g);
				s.origin.set(r.originX, r.originY);
				s.antialiasing = true;
				s.moves = false;
				node.visual = s;
				node.visualScaleX = 1;
				node.visualScaleY = 1;
				node.boundsMinX = r.bounds.minX;
				node.boundsMinY = r.bounds.minY;
				node.boundsMaxX = r.bounds.maxX;
				node.boundsMaxY = r.bounds.maxY;
				node.baseWidth = Math.max(1.0, r.bounds.maxX - r.bounds.minX);
				node.baseHeight = Math.max(1.0, r.bounds.maxY - r.bounds.minY);
				visuals.add(s);
			case "text":
				var td = obj.text;
				var size = Std.int(Math.max(1, td.fontSize));
				var boxW = td.boxWidth > 0 ? td.boxWidth : 200;
				var boxH = td.boxHeight > 0 ? td.boxHeight : 60;
				var t = new FlxText(0, 0, boxW, td.content, size, false);
				var align:FlxTextAlign = FlxTextAlign.LEFT;
				if (td.align == "center") align = FlxTextAlign.CENTER;
				else if (td.align == "right") align = FlxTextAlign.RIGHT;
				var col:FlxColor = 0xFF000000 | ColorUtil.toInt(td.color);
				t.setFormat(td.fontFamily, size, col, align, FlxTextBorderStyle.NONE, 0, false);
				t.letterSpacing = td.letterSpacing;
				t.bold = td.bold;
				t.italic = td.italic;
				t.antialiasing = true;
				t.moves = false;
				t.origin.set(boxW * 0.5, boxH * 0.5);
				node.visual = t;
				node.visualScaleX = 1;
				node.visualScaleY = 1;
				node.boundsMinX = -boxW * 0.5;
				node.boundsMinY = -boxH * 0.5;
				node.boundsMaxX = boxW * 0.5;
				node.boundsMaxY = boxH * 0.5;
				node.baseWidth = boxW;
				node.baseHeight = boxH;
				visuals.add(t);
			case "bitmap":
				var w = obj.width > 0 ? obj.width : 100.0;
				var h = obj.height > 0 ? obj.height : 100.0;
				var bmp:BitmapData = null;
				var asset = runtime.project.findAsset(obj.assetId);
				if (asset != null)
				{
					bmp = runtime.assetProvider.getBitmapData(asset.path);
				}
				if (bmp != null)
				{
					if (obj.width <= 0) w = bmp.width;
					if (obj.height <= 0) h = bmp.height;
					var g = FlxGraphic.fromBitmapData(bmp, true);
					var s = new FlxSprite();
					s.loadGraphic(g);
					s.origin.set(bmp.width * 0.5, bmp.height * 0.5);
					s.antialiasing = true;
					s.moves = false;
					node.visual = s;
					node.visualScaleX = bmp.width > 0 ? w / bmp.width : 1;
					node.visualScaleY = bmp.height > 0 ? h / bmp.height : 1;
					node.boundsMinX = -w * 0.5;
					node.boundsMinY = -h * 0.5;
					node.boundsMaxX = w * 0.5;
					node.boundsMaxY = h * 0.5;
					node.baseWidth = w;
					node.baseHeight = h;
					visuals.add(s);
				}
				else
				{
					runtime.logMissingBitmap(obj.assetId, obj.name);
					rebuildPlaceholder(node, w, h);
					node.contentSignature = sig;
				}
			default:
		}
	}

	// ---- Symbols -------------------------------------------------------------

	function updateSymbols(dt:Float):Void
	{
		var nodes:Array<SceneObject> = [];
		collectNodes(root, nodes);
		collectNodes(spawned, nodes);
		for (node in nodes)
		{
			if (node.destroyed || node.type != "instance" || node.symbol == null) continue;
			var symbol = node.symbol;
			var total = TimelineEval.totalFrames(symbol.layers);
			if (total <= 0) continue;
			var targetFrame = 0;
			if (symbol.type == "button")
			{
				var mx = runtime.mouseX();
				var my = runtime.mouseY();
				var hovered = pointInNode(node, mx, my);
				var state = hovered ? (runtime.mousePressed() ? 2 : 1) : 0;
				node.buttonState = state;
				targetFrame = state < total ? state : total - 1;
				if (hovered && runtime.mouseJustPressed())
				{
					runtime.emit("clicked", node.instanceName != "" ? node.instanceName : node.name);
				}
			}
			else if (symbol.type == "movieClip")
			{
				if (!node.symbolPaused)
				{
					node.symbolTime += dt;
					targetFrame = Std.int(Math.floor(node.symbolTime * runtime.project.frameRate)) % total;
				}
				else
				{
					targetFrame = node.symbolFrame >= 0 ? node.symbolFrame : 0;
				}
			}
			else
			{
				targetFrame = frame >= total ? total - 1 : frame;
			}
			if (targetFrame < 0) targetFrame = 0;
			if (targetFrame >= total) targetFrame = total - 1;
			if (targetFrame != node.symbolFrame)
			{
				node.symbolFrame = targetFrame;
				syncSymbolLayers(node, symbol, targetFrame);
			}
		}
	}

	function syncSymbolLayers(node:SceneObject, symbol:SymbolData, symbolFrame:Int):Void
	{
		for (layerIdx in 0...symbol.layers.length)
		{
			var layer = symbol.layers[layerIdx];
			var layerKey = "L" + layerIdx + "#";
			var eval = TimelineEval.evaluateLayer(layer, symbolFrame);
			var keep = new Map<String, Bool>();
			for (obj in eval.objects)
			{
				var key = layerKey + obj.id;
				keep.set(key, true);
				var child = node.childByKey.get(key);
				if (child == null)
				{
					child = createNode(obj, node, key);
					child.layerVisible = layer.visible;
					child.appliedSpanStart = eval.spanStart;
					child.appliedFrame = symbolFrame;
					child.tweened = eval.tweened;
					applyData(child, obj, true, true);
					node.childByKey.set(key, child);
					node.children.push(child);
				}
				else
				{
					child.layerVisible = layer.visible;
					applyTimelineState(child, eval.spanStart, eval.tweened, obj, symbolFrame);
				}
			}
			var removed:Array<SceneObject> = [];
			for (key in node.childByKey.keys())
			{
				if (StringTools.startsWith(key, layerKey) && !keep.exists(key)) removed.push(node.childByKey.get(key));
			}
			for (child in removed)
			{
				node.childByKey.remove(child.key);
				node.children.remove(child);
				removeNode(child);
			}
		}
	}

	// ---- World transforms and visuals ---------------------------------------

	function computeWorld(node:SceneObject, parent:SceneObject):Void
	{
		var rad = node.local.rotation * Math.PI / 180.0;
		var cs = Math.cos(rad);
		var sn = Math.sin(rad);
		var la = cs * node.local.scaleX;
		var lb = sn * node.local.scaleX;
		var lc = -sn * node.local.scaleY;
		var ld = cs * node.local.scaleY;
		if (parent == null)
		{
			node.wa = la;
			node.wb = lb;
			node.wc = lc;
			node.wd = ld;
			node.we = node.local.x;
			node.wf = node.local.y;
			node.wAlpha = node.local.alpha;
		}
		else
		{
			node.wa = parent.wa * la + parent.wc * lb;
			node.wb = parent.wb * la + parent.wd * lb;
			node.wc = parent.wa * lc + parent.wc * ld;
			node.wd = parent.wb * lc + parent.wd * ld;
			node.we = parent.wa * node.local.x + parent.wc * node.local.y + parent.we;
			node.wf = parent.wb * node.local.x + parent.wd * node.local.y + parent.wf;
			node.wAlpha = parent.wAlpha * node.local.alpha;
		}
		for (child in node.children) computeWorld(child, node);
	}

	public function updateWorldTransforms():Void
	{
		for (n in root) computeWorld(n, null);
		for (n in spawned) computeWorld(n, null);
	}

	function applyVisuals():Void
	{
		var nodes:Array<SceneObject> = [];
		collectNodes(root, nodes);
		collectNodes(spawned, nodes);
		for (node in nodes)
		{
			var v = node.visual;
			if (v == null) continue;
			v.x = node.we - v.origin.x;
			v.y = node.wf - v.origin.y;
			var sx = Math.sqrt(node.wa * node.wa + node.wb * node.wb);
			var sy = Math.sqrt(node.wc * node.wc + node.wd * node.wd);
			v.angle = Math.atan2(node.wb, node.wa) * 180.0 / Math.PI;
			v.scale.set(sx * node.visualScaleX, sy * node.visualScaleY);
			v.alpha = node.wAlpha;
			v.visible = node.visible && node.wAlpha > 0.002;
		}
	}

	// ---- Lookup, properties, lifecycle API ----------------------------------

	function collectNodes(list:Array<SceneObject>, out:Array<SceneObject>):Void
	{
		for (n in list)
		{
			if (n.destroyed) continue;
			out.push(n);
			collectNodes(n.children, out);
		}
	}

	public function allNodes():Array<SceneObject>
	{
		var out:Array<SceneObject> = [];
		collectNodes(root, out);
		collectNodes(spawned, out);
		return out;
	}

	public function findNode(nameOrInstanceName:String):SceneObject
	{
		if (nameOrInstanceName == null || nameOrInstanceName == "") return null;
		var all = allNodes();
		for (n in all)
		{
			if (n.instanceName == nameOrInstanceName) return n;
		}
		for (n in all)
		{
			if (n.name == nameOrInstanceName) return n;
		}
		return null;
	}

	static function toNum(v:Dynamic):Float
	{
		if (v == null) return 0;
		if (Std.isOfType(v, Bool)) return v ? 1 : 0;
		if (Std.isOfType(v, String))
		{
			var s:String = cast v;
			var f = Std.parseFloat(s);
			return Math.isNaN(f) ? 0 : f;
		}
		if (Std.isOfType(v, Float) || Std.isOfType(v, Int)) return v * 1.0;
		return 0;
	}

	static function toBool(v:Dynamic):Bool
	{
		if (v == null) return false;
		if (Std.isOfType(v, Bool)) return v == true;
		if (Std.isOfType(v, String)) return cast(v, String) != "";
		return toNum(v) != 0;
	}

	public function getProperty(node:SceneObject, property:String):Dynamic
	{
		if (node == null) return 0;
		switch (property)
		{
			case "x": return node.local.x;
			case "y": return node.local.y;
			case "rotation": return node.local.rotation;
			case "scaleX": return node.local.scaleX;
			case "scaleY": return node.local.scaleY;
			case "alpha": return node.local.alpha;
			case "visible": return node.visible;
			case "width":
				return node.baseWidth > 0 ? node.baseWidth : (node.data != null ? node.data.width : 0);
			case "height":
				return node.baseHeight > 0 ? node.baseHeight : (node.data != null ? node.data.height : 0);
			case "text":
				return (node.data != null && node.data.type == "text") ? node.data.text.content : "";
			case "velocityX": return node.velocityX;
			case "velocityY": return node.velocityY;
			case "worldX": return node.we;
			case "worldY": return node.wf;
			case "worldRotation": return Math.atan2(node.wb, node.wa) * 180.0 / Math.PI;
			case "name": return node.name;
			case "instanceName": return node.instanceName;
			case "buttonState": return node.buttonState;
			default: return 0;
		}
	}

	public function setProperty(node:SceneObject, property:String, value:Dynamic):Void
	{
		if (node == null) return;
		switch (property)
		{
			case "x": node.local.x = toNum(value);
			case "y": node.local.y = toNum(value);
			case "rotation": node.local.rotation = toNum(value);
			case "scaleX": node.local.scaleX = toNum(value);
			case "scaleY": node.local.scaleY = toNum(value);
			case "alpha": node.local.alpha = toNum(value);
			case "visible":
				node.visible = toBool(value);
				node.manualVisible = true;
			case "width":
				if (node.baseWidth > 0) node.local.scaleX = toNum(value) / node.baseWidth;
			case "height":
				if (node.baseHeight > 0) node.local.scaleY = toNum(value) / node.baseHeight;
			case "text":
				if (node.data != null && node.data.type == "text")
				{
					node.data.text.content = Std.string(value);
					node.contentSignature = "";
					applyData(node, node.data, false, true);
				}
			case "velocityX": node.velocityX = toNum(value);
			case "velocityY": node.velocityY = toNum(value);
			case "name": node.name = Std.string(value);
			case "instanceName": node.instanceName = Std.string(value);
			default:
		}
	}

	public function destroyByName(name:String):Bool
	{
		var node = findNode(name);
		if (node == null) return false;
		if (node.parent != null)
		{
			node.parent.children.remove(node);
			node.parent.childByKey.remove(node.key);
		}
		else
		{
			if (!spawned.remove(node))
			{
				root.remove(node);
				rootByKey.remove(node.key);
			}
		}
		removeNode(node);
		return true;
	}

	public function spawn(name:String, x:Float, y:Float):Bool
	{
		if (name == null || name == "") return false;
		var symbol = runtime.project.findSymbol(name);
		var template = symbol == null ? runtime.project.findObjectTemplate(name) : null;
		if (symbol == null && template == null)
		{
			runtime.log("spawn: unknown symbol or object '" + name + "'");
			return false;
		}
		spawnCounter++;
		var obj = template != null ? template.clone() : new ObjectData();
		if (symbol != null)
		{
			obj.type = "instance";
			obj.symbolId = symbol.id;
			obj.name = symbol.name;
			obj.width = symbol.width;
			obj.height = symbol.height;
		}
		obj.id = "spawn_" + spawnCounter + "_" + Std.int(Math.random() * 1000000);
		obj.transform = obj.transform != null ? obj.transform : new TransformData();
		obj.transform.x = x;
		obj.transform.y = y;
		var node = createNode(obj, null, "spawn#" + obj.id);
		node.spawned = true;
		node.layerVisible = true;
		node.appliedSpanStart = -777000 - spawnCounter;
		node.appliedFrame = -1;
		applyData(node, obj, true, true);
		spawned.push(node);
		computeWorld(node, null);
		return true;
	}

	public function gotoFrame(node:SceneObject, frameValue:Int, play:Bool):Void
	{
		if (node == null || node.symbol == null) return;
		var symbol = node.symbol;
		if (symbol.type != "movieClip" && symbol.type != "button") return;
		var total = TimelineEval.totalFrames(symbol.layers);
		if (total <= 0) return;
		var f = frameValue;
		if (f < 0) f = 0;
		if (f >= total) f = ((f % total) + total) % total;
		if (symbol.type == "movieClip")
		{
			node.symbolTime = f / runtime.project.frameRate;
			node.symbolPaused = !play;
		}
		node.symbolFrame = -1;
		if (!play)
		{
			node.symbolFrame = f;
			syncSymbolLayers(node, symbol, f);
		}
	}

	// ---- Collision and picking ----------------------------------------------

	public function worldAabb(node:SceneObject):Aabb
	{
		if (node == null || node.destroyed) return null;
		if ((node.type == "group" || node.type == "instance") && node.children.length > 0)
		{
			var any = false;
			var x0 = 0.0;
			var y0 = 0.0;
			var x1 = 0.0;
			var y1 = 0.0;
			for (child in node.children)
			{
				var b = worldAabb(child);
				if (b == null) continue;
				if (!any)
				{
					x0 = b.x0;
					y0 = b.y0;
					x1 = b.x1;
					y1 = b.y1;
					any = true;
				}
				else
				{
					if (b.x0 < x0) x0 = b.x0;
					if (b.y0 < y0) y0 = b.y0;
					if (b.x1 > x1) x1 = b.x1;
					if (b.y1 > y1) y1 = b.y1;
				}
			}
			if (any) return { x0: x0, y0: y0, x1: x1, y1: y1 };
		}
		var xMin = 1e30;
		var yMin = 1e30;
		var xMax = -1e30;
		var yMax = -1e30;
		var corners = [
			[node.boundsMinX, node.boundsMinY],
			[node.boundsMaxX, node.boundsMinY],
			[node.boundsMaxX, node.boundsMaxY],
			[node.boundsMinX, node.boundsMaxY]
		];
		for (c in corners)
		{
			var px = node.wa * c[0] + node.wc * c[1] + node.we;
			var py = node.wb * c[0] + node.wd * c[1] + node.wf;
			if (px < xMin) xMin = px;
			if (px > xMax) xMax = px;
			if (py < yMin) yMin = py;
			if (py > yMax) yMax = py;
		}
		return { x0: xMin, y0: yMin, x1: xMax, y1: yMax };
	}

	public function pointInNode(node:SceneObject, x:Float, y:Float):Bool
	{
		if (node == null || node.destroyed) return false;
		if ((node.type == "group" || node.type == "instance") && node.children.length > 0)
		{
			for (child in node.children)
			{
				if (pointInNode(child, x, y)) return true;
			}
			return false;
		}
		var det = node.wa * node.wd - node.wb * node.wc;
		if (Math.abs(det) < 1e-9) return false;
		var dx = x - node.we;
		var dy = y - node.wf;
		var lx = (node.wd * dx - node.wc * dy) / det;
		var ly = (-node.wb * dx + node.wa * dy) / det;
		return lx >= node.boundsMinX && lx <= node.boundsMaxX && ly >= node.boundsMinY && ly <= node.boundsMaxY;
	}

	public function objectsCollide(aName:String, bName:String):Bool
	{
		var a = findNode(aName);
		var b = findNode(bName);
		if (a == null || b == null) return false;
		var ba = worldAabb(a);
		var bb = worldAabb(b);
		if (ba == null || bb == null) return false;
		return ba.x0 <= bb.x1 && ba.x1 >= bb.x0 && ba.y0 <= bb.y1 && ba.y1 >= bb.y0;
	}
}
