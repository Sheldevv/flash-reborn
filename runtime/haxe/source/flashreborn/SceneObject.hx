package flashreborn;

import flixel.FlxSprite;
import flashreborn.Types.ObjectData;
import flashreborn.Types.SymbolData;
import flashreborn.Types.TransformData;

// One live object in a running scene. Leaf objects (shape, text, bitmap) own an FlxSprite
// visual; group and symbol-instance nodes own children. World transforms are stored as a
// 2D affine matrix (wa, wb, wc, wd, we, wf) composed through the parent chain.
class SceneObject
{
	public var key:String = "";
	public var id:String = "";
	public var name:String = "";
	public var instanceName:String = "";
	public var type:String = "shape";
	public var parent:SceneObject = null;
	public var children:Array<SceneObject> = [];
	public var childByKey:Map<String, SceneObject> = new Map();
	public var visual:FlxSprite = null;
	public var visualScaleX:Float = 1;
	public var visualScaleY:Float = 1;
	public var data:ObjectData = null;
	public var local:TransformData = new TransformData();
	public var visible:Bool = true;
	public var layerVisible:Bool = true;
	public var manualVisible:Bool = false;
	public var velocityX:Float = 0;
	public var velocityY:Float = 0;
	public var destroyed:Bool = false;
	public var contentSignature:String = "";
	public var appliedSpanStart:Int = -999999;
	public var appliedFrame:Int = -1;
	public var tweened:Bool = false;
	public var symbol:SymbolData = null;
	public var symbolTime:Float = 0;
	public var symbolFrame:Int = -1;
	public var symbolPaused:Bool = false;
	public var buttonState:Int = 0;
	public var spawned:Bool = false;

	// Local geometry bounds (in the object's own coordinate space).
	public var baseWidth:Float = 100;
	public var baseHeight:Float = 100;
	public var boundsMinX:Float = -50;
	public var boundsMinY:Float = -50;
	public var boundsMaxX:Float = 50;
	public var boundsMaxY:Float = 50;

	// World matrix: x' = wa*x + wc*y + we ; y' = wb*x + wd*y + wf
	public var wa:Float = 1;
	public var wb:Float = 0;
	public var wc:Float = 0;
	public var wd:Float = 1;
	public var we:Float = 0;
	public var wf:Float = 0;
	public var wAlpha:Float = 1;

	public function new() {}
}
