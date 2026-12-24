package flashreborn;

import flashreborn.Types.ColorUtil;

import flashreborn.Types.ObjectData;
import flashreborn.Types.SubPathData;
import flashreborn.Types.VectorPathData;
import flashreborn.Types.Rgba;
import openfl.display.BitmapData;
import openfl.display.CapsStyle;
import openfl.display.GradientType;
import openfl.display.Graphics;
import openfl.display.JointStyle;
import openfl.display.SpreadMethod;
import openfl.display.Sprite;
import openfl.geom.Matrix;

typedef ShapeBounds = { minX:Float, minY:Float, maxX:Float, maxY:Float };

class RasterizedShape
{
	public var bitmap:BitmapData;
	public var originX:Float = 0;
	public var originY:Float = 0;
	public var bounds:ShapeBounds;

	public function new(bitmap, originX, originY, bounds)
	{
		this.bitmap = bitmap;
		this.originX = originX;
		this.originY = originY;
		this.bounds = bounds;
	}
}

// Rasterizes vector shapes into BitmapData so they can be drawn by FlxSprite. Vector
// paths remain the source of truth in the document; this is only the Flixel presentation.
class ShapeRasterizer
{
	public static function computeBounds(data:ObjectData):ShapeBounds
	{
		var any = false;
		var minX = 0.0;
		var minY = 0.0;
		var maxX = 0.0;
		var maxY = 0.0;
		inline function include(x:Float, y:Float):Void
		{
			if (!any)
			{
				minX = maxX = x;
				minY = maxY = y;
				any = true;
			}
			else
			{
				if (x < minX) minX = x;
				if (x > maxX) maxX = x;
				if (y < minY) minY = y;
				if (y > maxY) maxY = y;
			}
		}
		for (path in data.paths)
		{
			for (sub in path.subpaths)
			{
				for (n in sub.nodes)
				{
					include(n.x, n.y);
					if (n.hasIn) include(n.inX, n.inY);
					if (n.hasOut) include(n.outX, n.outY);
				}
			}
		}
		if (!any) return { minX: 0, minY: 0, maxX: 0, maxY: 0 };
		if (data.stroke.enabled && data.stroke.width > 0)
		{
			var half = data.stroke.width * 0.5;
			minX -= half;
			minY -= half;
			maxX += half;
			maxY += half;
		}
		return { minX: minX, minY: minY, maxX: maxX, maxY: maxY };
	}

	static function tracePath(g:Graphics, data:ObjectData):Void
	{
		for (path in data.paths)
		{
			for (sub in path.subpaths)
			{
				traceSubPath(g, sub);
			}
		}
	}

	static function traceSubPath(g:Graphics, sub:SubPathData):Void
	{
		var n = sub.nodes.length;
		if (n == 0) return;
		g.moveTo(sub.nodes[0].x, sub.nodes[0].y);
		var segments = sub.closed ? n : n - 1;
		for (i in 0...segments)
		{
			var a = sub.nodes[i];
			var b = sub.nodes[(i + 1) % n];
			if (a.hasOut || b.hasIn)
			{
				var c1x = a.hasOut ? a.outX : a.x;
				var c1y = a.hasOut ? a.outY : a.y;
				var c2x = b.hasIn ? b.inX : b.x;
				var c2y = b.hasIn ? b.inY : b.y;
				g.cubicCurveTo(c1x, c1y, c2x, c2y, b.x, b.y);
			}
			else
			{
				g.lineTo(b.x, b.y);
			}
		}
		if (sub.closed)
		{
			g.lineTo(sub.nodes[0].x, sub.nodes[0].y);
		}
	}

	static function fillGraphics(g:Graphics, data:ObjectData, b:ShapeBounds):Void
	{
		var fill = data.fill;
		if (fill.type == "none") return;
		if (fill.type == "linearGradient" || fill.type == "radialGradient")
		{
			var c1 = ColorUtil.toInt(fill.color);
			var c2 = ColorUtil.toInt(fill.color2);
			var colors = [c1, c2];
			var alphas = [fill.color.a, fill.color2.a];
			var ratios = [0, 255];
			var cx = (b.minX + b.maxX) * 0.5;
			var cy = (b.minY + b.maxY) * 0.5;
			var m = new Matrix();
			if (fill.type == "linearGradient")
			{
				m.createGradientBox(Math.max(1.0, b.maxX - b.minX), Math.max(1.0, b.maxY - b.minY), fill.angle * Math.PI / 180.0, b.minX, b.minY);
				g.beginGradientFill(GradientType.LINEAR, colors, alphas, ratios, m, SpreadMethod.PAD);
			}
			else
			{
				var radius = Math.max(1.0, Math.max(b.maxX - b.minX, b.maxY - b.minY) * 0.5);
				m.createGradientBox(radius * 2, radius * 2, 0, cx - radius, cy - radius);
				g.beginGradientFill(GradientType.RADIAL, colors, alphas, ratios, m, SpreadMethod.PAD);
			}
		}
		else
		{
			g.beginFill(ColorUtil.toInt(fill.color), fill.color.a);
		}
		tracePath(g, data);
		g.endFill();
	}

	static function strokeGraphics(g:Graphics, data:ObjectData):Void
	{
		var stroke = data.stroke;
		if (!stroke.enabled || stroke.width <= 0) return;
		var cap = switch (stroke.cap)
		{
			case "butt": CapsStyle.NONE;
			case "square": CapsStyle.SQUARE;
			default: CapsStyle.ROUND;
		};
		var join = switch (stroke.join)
		{
			case "miter": JointStyle.MITER;
			case "bevel": JointStyle.BEVEL;
			default: JointStyle.ROUND;
		};
		g.lineStyle(stroke.width, ColorUtil.toInt(stroke.color), stroke.color.a, false, cap, join, 3.0);
		tracePath(g, data);
		g.lineStyle();
	}

	public static function rasterizeShape(data:ObjectData):RasterizedShape
	{
		var b = computeBounds(data);
		var pad = 2.0;
		var halfW = Math.ceil(Math.max(Math.abs(b.minX), Math.abs(b.maxX)) + pad);
		var halfH = Math.ceil(Math.max(Math.abs(b.minY), Math.abs(b.maxY)) + pad);
		if (halfW < 1) halfW = 1;
		if (halfH < 1) halfH = 1;
		var w = Std.int(halfW * 2);
		var h = Std.int(halfH * 2);
		var sprite = new Sprite();
		var g = sprite.graphics;
		fillGraphics(g, data, b);
		strokeGraphics(g, data);
		var bitmap = new BitmapData(w, h, true, 0x00000000);
		var m = new Matrix();
		m.translate(halfW, halfH);
		bitmap.draw(sprite, m);
		return new RasterizedShape(bitmap, halfW, halfH, b);
	}
}
