package flashreborn;

import flixel.FlxG;
import flixel.FlxState;
import flixel.text.FlxText;
import flixel.util.FlxColor;

// FlxState that hosts a Runtime: creates the scene world, adds its visual group and
// forwards update ticks. If the embedded project cannot be loaded, a readable error
// message is shown instead of a blank screen.
class RuntimeState extends FlxState
{
	public var runtime:Runtime = null;
	public var errorText:FlxText = null;

	override public function create():Void
	{
		super.create();
		bgColor = FlxColor.fromString("#1e1e1e");

		var project = RuntimeBoot.loadProject();
		if (project == null)
		{
			showError(RuntimeBoot.lastError);
			return;
		}

		runtime = new Runtime(project);
		add(runtime.world.visuals);
		runtime.start();
		if (runtime.world.scene == null) showError("The project has no scenes to play.");
	}

	function showError(message:String):Void
	{
		if (errorText != null) return;
		errorText = new FlxText(20, 20, FlxG.width - 40, "Flash: Reborn Player\n\n" + message, 16);
		errorText.color = FlxColor.WHITE;
		add(errorText);
	}

	override public function update(elapsed:Float):Void
	{
		super.update(elapsed);
		if (runtime != null) runtime.update(elapsed);
	}
}
