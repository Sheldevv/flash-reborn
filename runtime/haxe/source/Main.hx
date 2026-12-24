package;

import flixel.FlxG;
import flixel.FlxGame;
import flashreborn.RuntimeBoot;
import flashreborn.RuntimeState;

// Entry point of the exported Flash: Reborn player. The game window size follows the
// first scene of the embedded project.fbr; RuntimeState runs the actual content.
class Main extends FlxGame
{
	static inline var DEFAULT_WIDTH:Int = 550;
	static inline var DEFAULT_HEIGHT:Int = 400;

	static function pickSize():Array<Int>
	{
		var project = RuntimeBoot.loadProject();
		var w = DEFAULT_WIDTH;
		var h = DEFAULT_HEIGHT;
		if (project != null && project.scenes.length > 0)
		{
			var s = project.scenes[project.entrySceneIndex()];
			if (s != null && s.width >= 64 && s.height >= 64)
			{
				w = Std.int(s.width);
				h = Std.int(s.height);
			}
		}
		else if (project != null && project.runtimeWidth >= 64 && project.runtimeHeight >= 64)
		{
			w = Std.int(project.runtimeWidth);
			h = Std.int(project.runtimeHeight);
		}
		return [w, h];
	}

	public function new()
	{
		var size = pickSize();
		super(size[0], size[1], RuntimeState, 60, 60, true);
	}
}
