using Mesen.Config;
using Mesen.Debugger.Utilities;
using Mesen.Interop;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace Mesen.Utilities
{
	internal class TestRunner
	{
		internal static int Run(string[] args)
		{
			ConfigManager.DisableSaveSettings = true;
			CommandLineHelper commandLineHelper = new(args, true);

			if(commandLineHelper.FilesToLoad.Count != 1) {
				//No rom specified
				return -1;
			}

			EmuApi.InitDll();

			int timeout = commandLineHelper.TestRunnerTimeout;
			ConfigManager.Config.ApplyConfig();

			EmuApi.InitializeEmu(ConfigManager.HomeFolder, IntPtr.Zero, IntPtr.Zero, true, true, true, true);
			EmuApi.Pause();

			ConfigApi.SetEmulationFlag(EmulationFlags.ConsoleMode, true);

			if(!EmuApi.LoadRom(commandLineHelper.FilesToLoad[0], string.Empty)) {
				return -1;
			}

			string? restore = Environment.GetEnvironmentVariable("M3D_START_STATE");
            if(File.Exists(restore)) EmuApi.LoadStateFile(restore);
            string? capture = Environment.GetEnvironmentVariable("M3D_DEMO_SAVE");
            if(!uint.TryParse(Environment.GetEnvironmentVariable("M3D_DEMO_AT"),out uint captureFrame)) captureFrame = 4200;
            // Record actual input polls after the optional Lua driver runs.
            // Replay exercises Mesen's own movie reader with no script supplying input.
            string? tour = Environment.GetEnvironmentVariable("M3D_MOVIE");
            if(File.Exists(tour)) {
                RecordApi.MoviePlay(tour);
                if(!RecordApi.MoviePlaying()) {
                    Console.Error.WriteLine("Falha ao abrir o percurso do Mesen.");
                    EmuApi.Stop();
                    EmuApi.Release();
                    return -1;
                }
            } else if(commandLineHelper.MovieToRecord is string recording && !File.Exists(recording)) {
                Console.WriteLine("Inicio do percurso " + EmuApi.GetTimingInfo(CpuType.Snes).FrameCount);
                RecordApi.MovieRecord(new RecordMovieOptions(recording, "", "Mesen3D replay", RecordMovieFrom.CurrentState));
            }
            DebugWorkspaceManager.Load();

			foreach(string luaScript in commandLineHelper.LuaScriptsToLoad) {
				try {
					string script = File.ReadAllText(luaScript);
					string path = (Path.GetDirectoryName(luaScript) ?? Program.OriginalFolder) + Path.DirectorySeparatorChar;
					int scriptId = DebugApi.LoadScript(luaScript, path, script);
				} catch { }
			}

			ConfigApi.SetEmulationFlag(EmulationFlags.MaximumSpeed, true);
			EmuApi.Resume();

			int result = -1;
			Stopwatch sw = Stopwatch.StartNew();
			while(sw.ElapsedMilliseconds < timeout * 1000) {
				System.Threading.Thread.Sleep(capture == null ? 100 : 5);
                if(capture != null && EmuApi.IsRunning() && EmuApi.GetTimingInfo(CpuType.Snes).FrameCount >= captureFrame) {
                    EmuApi.SaveStateFile(capture);
                    capture = null;
                }

				if(!EmuApi.IsRunning()) {
					result = EmuApi.GetStopCode();
					break;
				}
			}

			EmuApi.Stop();
			EmuApi.Release();
			return result;
		}
	}
}
