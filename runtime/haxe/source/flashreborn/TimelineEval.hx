package flashreborn;

import flashreborn.Types.ColorUtil;

import flashreborn.Types.LayerData;
import flashreborn.Types.FrameSpanData;
import flashreborn.Types.ObjectData;
import flashreborn.Types.TransformData;
import flashreborn.Types.TweenData;

typedef EvalResult = {
	var spanStart:Int;
	var spanIndex:Int;
	var tweened:Bool;
	var tween:TweenData;
	var objects:Array<ObjectData>;
}

// Evaluates frame spans and motion tweens. Mirrors the Studio's animation/TimelineEval.cpp.
class TimelineEval
{
	public static function layerFrames(layer:LayerData):Int
	{
		if (layer.spans.length == 0) return 0;
		var last = layer.spans[layer.spans.length - 1];
		return last.start + last.length;
	}

	public static function totalFrames(layers:Array<LayerData>):Int
	{
		var total = 0;
		for (layer in layers)
		{
			var f = layerFrames(layer);
			if (f > total) total = f;
		}
		return total;
	}

	public static function spanIndexAt(layer:LayerData, frame:Int):Int
	{
		for (i in 0...layer.spans.length)
		{
			if (layer.spans[i].contains(frame)) return i;
		}
		return -1;
	}

	static function findById(objects:Array<ObjectData>, id:String):ObjectData
	{
		for (o in objects)
		{
			if (o.id == id) return o;
		}
		return null;
	}

	public static function lerpAngle(a:Float, b:Float, t:Float):Float
	{
		if (t <= 0.0) return a;
		if (t >= 1.0) return b;
		var delta = ((b - a + 540.0) % 360.0) - 180.0;
		var result = a + delta * t;
		if (result > 180.0) result = ((result + 180.0) % 360.0) - 180.0;
		return result;
	}

	static function lerp(a:Float, b:Float, t:Float):Float
	{
		return a + (b - a) * t;
	}

	// Interpolates "current" toward "target" by eased progress t (mutates current).
	public static function applyTween(current:ObjectData, target:ObjectData, t:Float):Void
	{
		var c = current.transform;
		var g = target.transform;
		c.x = lerp(c.x, g.x, t);
		c.y = lerp(c.y, g.y, t);
		c.rotation = lerpAngle(c.rotation, g.rotation, t);
		c.scaleX = lerp(c.scaleX, g.scaleX, t);
		c.scaleY = lerp(c.scaleY, g.scaleY, t);
		c.alpha = lerp(c.alpha, g.alpha, t);

		current.fill.color = ColorUtil.lerp(current.fill.color, target.fill.color, t);
		current.fill.color2 = ColorUtil.lerp(current.fill.color2, target.fill.color2, t);
		current.fill.angle = lerpAngle(current.fill.angle, target.fill.angle, t);
		current.stroke.color = ColorUtil.lerp(current.stroke.color, target.stroke.color, t);
		current.stroke.width = lerp(current.stroke.width, target.stroke.width, t);

		current.text.color = ColorUtil.lerp(current.text.color, target.text.color, t);
		current.text.fontSize = lerp(current.text.fontSize, target.text.fontSize, t);
		current.text.letterSpacing = lerp(current.text.letterSpacing, target.text.letterSpacing, t);

		if (current.type == "group")
		{
			for (child in current.children)
			{
				var targetChild = findById(target.children, child.id);
				if (targetChild != null) applyTween(child, targetChild, t);
			}
		}
	}

	public static function evaluateLayer(layer:LayerData, frame:Int):EvalResult
	{
		var index = spanIndexAt(layer, frame);
		if (index < 0)
		{
			return { spanStart: -1, spanIndex: -1, tweened: false, tween: null, objects: [] };
		}
		var span = layer.spans[index];
		var result:EvalResult = {
			spanStart: span.start,
			spanIndex: index,
			tweened: false,
			tween: span.tween,
			objects: []
		};
		for (o in span.objects) result.objects.push(o.clone());
		if (span.tween.type == "motion" && index + 1 < layer.spans.length)
		{
			var next = layer.spans[index + 1];
			var duration = next.start - span.start;
			if (duration > 0)
			{
				var raw = (frame - span.start) / duration;
				if (raw < 0.0) raw = 0.0;
				if (raw > 1.0) raw = 1.0;
				var eased = Easing.apply(span.tween, raw);
				for (o in result.objects)
				{
					var target = findById(next.objects, o.id);
					if (target != null) applyTween(o, target, eased);
				}
				result.tweened = true;
			}
		}
		return result;
	}
}
