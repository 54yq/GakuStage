using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;

internal static class CleanLegacyStage
{
    private sealed class Change
    {
        internal readonly string Source;
        internal readonly string Destination;
        internal readonly bool Directory;

        internal Change(string source, string destination, bool directory)
        {
            Source = source;
            Destination = destination;
            Directory = directory;
        }
    }

    private static bool Exists(string path)
    {
        try { File.GetAttributes(path); return true; }
        catch (FileNotFoundException) { return false; }
        catch (DirectoryNotFoundException) { return false; }
    }

    private static void CheckNoLink(string path)
    {
        if (Exists(path) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
            throw new IOException("拒绝处理链接或联接目录：" + path);
    }

    private static void CheckTree(string path)
    {
        CheckNoLink(path);
        if (Directory.Exists(path))
            foreach (string child in Directory.EnumerateFileSystemEntries(path))
                CheckTree(child);
    }

    private static string FindGame()
    {
        for (DirectoryInfo current = new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory);
             current != null; current = current.Parent)
        {
            if (File.Exists(Path.Combine(current.FullName, "gakumas.exe")) &&
                Directory.Exists(Path.Combine(current.FullName, "GakuLoader", "plugins")))
            {
                CheckNoLink(current.FullName);
                CheckNoLink(Path.Combine(current.FullName, "GakuLoader"));
                CheckNoLink(Path.Combine(current.FullName, "GakuLoader", "plugins"));
                return current.FullName;
            }
        }
        throw new IOException("请把工具放到游戏根目录或其任意子目录后再运行。没有找到同时包含 gakumas.exe 和 GakuLoader\\plugins 的目录。");
    }

    private static void EnsureGameStopped(string game)
    {
        string target = Path.Combine(game, "gakumas.exe");
        foreach (Process process in Process.GetProcessesByName("gakumas"))
        {
            using (process)
            {
                try
                {
                    if (!process.HasExited && String.Equals(process.MainModule.FileName, target, StringComparison.OrdinalIgnoreCase))
                        throw new IOException("请完全退出这套游戏后再清理。");
                }
                catch (System.ComponentModel.Win32Exception)
                {
                    throw new IOException("无法确认游戏进程的安装位置。请退出游戏后重试。");
                }
                catch (InvalidOperationException)
                {
                    if (!process.HasExited) throw;
                }
            }
        }
    }

    private static string AvailableDestination(string path)
    {
        string candidate = path;
        for (int index = 1; Exists(candidate); ++index)
        {
            string suffix = index == 1 ? ".legacy" : ".legacy-" + index;
            candidate = Path.Combine(Path.GetDirectoryName(path),
                Path.GetFileNameWithoutExtension(path) + suffix + Path.GetExtension(path));
        }
        return candidate;
    }

    private static void AddBackup(List<Change> plan, string source, string destination, bool directory)
    {
        CheckNoLink(source);
        if (directory ? Directory.Exists(source) : File.Exists(source))
        {
            CheckTree(source);
            if (directory && AppDomain.CurrentDomain.BaseDirectory.StartsWith(
                source + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                throw new IOException("请先把清理工具移到游戏根目录，再运行：" + source);
            plan.Add(new Change(source, destination, directory));
        }
    }

    private static List<Change> CreatePlan(string game, out string backup)
    {
        string loader = Path.Combine(game, "GakuLoader");
        string plugins = Path.Combine(loader, "plugins");
        string configRoot = Path.Combine(loader, "Configs");
        string config = Path.Combine(configRoot, "gakustage");
        string stage = Path.Combine(plugins, "GakuStage");
        string external = Path.Combine(stage, "ExternalStage");
        var plan = new List<Change>();
        string backupRoot = Path.Combine(loader, "GakuStage-UpgradeBackup");
        CheckNoLink(backupRoot);
        backup = AvailableDestination(Path.Combine(backupRoot, DateTime.Now.ToString("yyyyMMdd-HHmmss")));
        string backupPlugins = Path.Combine(backup, "plugins");
        string backupStage = Path.Combine(backupPlugins, "GakuStage");

        CheckNoLink(configRoot);
        CheckNoLink(config);
        CheckNoLink(stage);
        CheckNoLink(external);
        foreach (string name in new[] { "SubtitleStyle", "Downloader", "AudioCache" })
        {
            string old = Path.Combine(plugins, "GakuStage." + name + ".json");
            CheckNoLink(old);
            if (File.Exists(old))
                plan.Add(new Change(old, AvailableDestination(Path.Combine(config, name + ".json")), false));
        }

        string oldExternal = Path.Combine(plugins, "GakuStage.ExternalStage");
        CheckNoLink(oldExternal);
        if (Directory.Exists(oldExternal))
        {
            CheckTree(oldExternal);
            var destinations = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (string entry in Directory.EnumerateFileSystemEntries(oldExternal))
            {
                string destination = AvailableDestination(Path.Combine(external, Path.GetFileName(entry)));
                while (!destinations.Add(destination))
                    destination = AvailableDestination(destination + ".legacy");
                plan.Add(new Change(entry, destination, Directory.Exists(entry)));
            }
            // Delete only the now-empty source folder. Newly added content is left alone.
            plan.Add(new Change(oldExternal, null, false));
        }

        // The flat 1.2 layout and the organized 1.3 layout can coexist.
        foreach (string dir in new[] { "GakuStage.Assets", "GakuStage.UI" })
            AddBackup(plan, Path.Combine(plugins, dir), Path.Combine(backupPlugins, dir), true);
        foreach (string file in new[] { "GakuStage.NativeAudio.json", "GakuStage.AudioRecipes.json", "GakuStage.AudioCache.example.json" })
            AddBackup(plan, Path.Combine(plugins, file), Path.Combine(backupPlugins, file), false);

        foreach (string dir in new[] { "Assets", "UI", "OctoCache", "OctoStaging" })
            AddBackup(plan, Path.Combine(stage, dir), Path.Combine(backupStage, dir), true);
        foreach (string file in new[] { "NativeAudio.json", "AudioRecipes.json", "StageOctoObjects.tsv" })
            AddBackup(plan, Path.Combine(stage, file), Path.Combine(backupStage, file), false);

        AddBackup(plan, Path.Combine(plugins, "GakuStage.dll"), Path.Combine(backupPlugins, "GakuStage.dll"), false);
        foreach (string oldDll in Directory.EnumerateFiles(plugins, "GakuStage.dll.pre-*.loaded-backup"))
            AddBackup(plan, oldDll, Path.Combine(backupPlugins, Path.GetFileName(oldDll)), false);
        return plan;
    }

    private static void Apply(List<Change> plan)
    {
        foreach (Change item in plan)
        {
            CheckTree(item.Source);
            if (item.Destination != null)
            {
                string destinationParent = Path.GetDirectoryName(item.Destination);
                for (DirectoryInfo parent = new DirectoryInfo(destinationParent); parent != null; parent = parent.Parent)
                    CheckNoLink(parent.FullName);
                Directory.CreateDirectory(destinationParent);
                if (item.Directory) Directory.Move(item.Source, item.Destination);
                else File.Move(item.Source, item.Destination);
            }
            else Directory.Delete(item.Source, false);
            Console.WriteLine("已处理  " + item.Source);
        }
    }

    private static int Run(string[] args)
    {
        if (args.Length > 1 || (args.Length == 1 && args[0] != "--list"))
            throw new ArgumentException("用法：GakuStage-CleanLegacy.exe [--list]");
        string game = FindGame();
        Console.WriteLine("游戏目录  " + game);
        string backup;
        List<Change> plan = CreatePlan(game, out backup);
        if (plan.Count == 0)
        {
            Console.WriteLine("没有找到需要清理的旧版 GakuStage 文件。");
            return 0;
        }
        foreach (Change item in plan)
            Console.WriteLine(item.Destination == null
                ? "清理空目录  " + item.Source
                : (item.Destination.StartsWith(backup + Path.DirectorySeparatorChar,
                       StringComparison.OrdinalIgnoreCase) ? "移出并备份  " : "迁移  ") +
                    item.Source + Environment.NewLine + "  到  " + item.Destination);
        if (args.Length == 1) return 0;
        EnsureGameStopped(game);
        Console.WriteLine("请在安装新版之前运行。将移出 1.2 与 1.3 的旧插件及资源。");
        Console.WriteLine("游戏原生 Octo、现有 ExternalStage 和 Configs 不在卸载范围内。");
        Console.WriteLine("旧插件和资源备份至  " + backup);
        Console.Write("确认后输入 DELETE 并按 Enter：");
        if (Console.ReadLine() != "DELETE")
        {
            Console.WriteLine("已取消，文件未改动。");
            return 0;
        }
        EnsureGameStopped(game);
        Apply(plan);
        Console.WriteLine("旧版清理完成。可将新版 GakuStage 解压到 GakuLoader\\plugins。");
        return 0;
    }

    public static int Main(string[] args)
    {
        Console.OutputEncoding = new UTF8Encoding(false);
        int result;
        try { result = Run(args); }
        catch (Exception error)
        {
            Console.Error.WriteLine(error.Message);
            result = 1;
        }
        if (args.Length == 0 && !Console.IsInputRedirected)
        {
            Console.WriteLine("按 Enter 关闭窗口。");
            Console.ReadLine();
        }
        return result;
    }
}
