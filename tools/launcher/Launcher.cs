// Tiny Parallax.exe that carries the app icon and starts the GUI from the project's virtual environment.
using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

[assembly: System.Reflection.AssemblyTitle("Parallax")]
[assembly: System.Reflection.AssemblyProduct("Parallax")]
[assembly: System.Reflection.AssemblyDescription("Glasses-free 3D launcher")]

static class Launcher
{
    [STAThread]
    static int Main(string[] args)
    {
        string root = AppDomain.CurrentDomain.BaseDirectory;
        string pythonw = Path.Combine(root, ".venv", "Scripts", "pythonw.exe");
        if (!File.Exists(pythonw))
        {
            MessageBox.Show("Could not find " + pythonw + "\n\nKeep Parallax.exe in the Parallax project folder.", "Parallax",
                MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
        string extra = args.Length > 0 ? " " + string.Join(" ", Array.ConvertAll(args, a => "\"" + a + "\"")) : "";
        var info = new ProcessStartInfo(pythonw, "-m parallax" + extra)
        {
            WorkingDirectory = root,
            UseShellExecute = false,
        };
        Process.Start(info);
        return 0;
    }
}
