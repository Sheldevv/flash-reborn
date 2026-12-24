package flashreborn;

import flashreborn.Types.TweenData;

// Easing curves matching the Studio's animation/Easing.cpp.
class Easing
{
	static inline function bezierComponent(a:Float, b:Float, t:Float):Float
	{
		var u = 1.0 - t;
		return 3.0 * u * u * t * a + 3.0 * u * t * t * b + t * t * t;
	}

	static inline function bezierSlope(a:Float, b:Float, t:Float):Float
	{
		var u = 1.0 - t;
		return 3.0 * u * u * a + 6.0 * u * t * (b - a) + 3.0 * t * t * (1.0 - b);
	}

	public static function cubicBezierY(x1:Float, y1:Float, x2:Float, y2:Float, x:Float):Float
	{
		if (x <= 0.0) return 0.0;
		if (x >= 1.0) return 1.0;
		var t = x;
		for (i in 0...8)
		{
			var error = bezierComponent(x1, x2, t) - x;
			if (Math.abs(error) < 1e-7) return bezierComponent(y1, y2, t);
			var slope = bezierSlope(x1, x2, t);
			if (Math.abs(slope) < 1e-6) break;
			t -= error / slope;
			if (t < 0.0 || t > 1.0) break;
		}
		var low = 0.0;
		var high = 1.0;
		t = x;
		for (i in 0...40)
		{
			var value = bezierComponent(x1, x2, t);
			if (Math.abs(value - x) < 1e-7) break;
			if (value < x) low = t; else high = t;
			t = (low + high) * 0.5;
		}
		return bezierComponent(y1, y2, t);
	}

	public static function curveFor(tween:TweenData):Array<Float>
	{
		switch (tween.easing)
		{
			case "linear": return [0.0, 0.0, 1.0, 1.0];
			case "easeIn": return [0.42, 0.0, 1.0, 1.0];
			case "easeOut": return [0.0, 0.0, 0.58, 1.0];
			case "easeInOut": return [0.42, 0.0, 0.58, 1.0];
			case "custom":
				if (tween.curve != null && tween.curve.length == 4)
				{
					return [
						clamp01(tween.curve[0]),
						tween.curve[1],
						clamp01(tween.curve[2]),
						tween.curve[3]
					];
				}
				return [0.0, 0.0, 1.0, 1.0];
			default: return [0.0, 0.0, 1.0, 1.0];
		}
	}

	static inline function clamp01(v:Float):Float
	{
		return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
	}

	public static function apply(tween:TweenData, t:Float):Float
	{
		t = clamp01(t);
		if (tween == null || tween.type == "none" || tween.easing == "linear") return t;
		var c = curveFor(tween);
		return cubicBezierY(c[0], c[1], c[2], c[3], t);
	}
}
