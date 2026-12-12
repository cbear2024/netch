using System.Text;
using System.Text.RegularExpressions;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using Brush = System.Windows.Media.Brush;
using System.Windows.Threading;
using WpfButton = System.Windows.Controls.Button;
using WpfClipboard = System.Windows.Clipboard;
using WpfOrientation = System.Windows.Controls.Orientation;

namespace Netch.Ui.Pages;

[Fody.ConfigureAwait(true)]
public partial class LogsPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private const int MaxLines = 3000;
    private static readonly Regex Header = new(@"^\[(?<time>[^\]]+)\]\[(?<level>\w+)\]\s?(?<msg>.*)$", RegexOptions.Compiled);

    private readonly List<LogLine> _all = new();
    private readonly DispatcherTimer _timer;
    private readonly StackPanel _actions;
    private readonly ToggleButton _follow;
    private long _position;
    private string _appliedKey = string.Empty;
    private int _revision;

    public LogsPage()
    {
        InitializeComponent();
        _timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        _timer.Tick += (_, _) => ReadNew();

        _follow = new ToggleButton { Style = (Style)FindResource("ToggleAction"), Content = TrExtension.Tr("Auto scroll"), Tag = UiKit.GlyphScrollDown, IsChecked = true };
        var copy = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Copy"), Tag = UiKit.GlyphCopy };
        copy.Click += (_, _) =>
        {
            try
            {
                WpfClipboard.SetText(string.Join(Environment.NewLine, Visible().Select(l => l.Raw)));
                ShellView.Current?.ShowToast(TrExtension.Tr("Copy"));
            }
            catch
            {
                // clipboard busy
            }
        };

        var clear = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Clear view"), Tag = UiKit.GlyphDelete };
        clear.Click += (_, _) =>
        {
            _all.Clear();
            Apply();
        };

        var folder = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Open log folder"), Tag = UiKit.GlyphFolder };
        folder.Click += (_, _) => Utils.Utils.Open(Path.Combine(Global.NetchDir, "logging"));

        _actions = new StackPanel
        {
            Orientation = WpfOrientation.Horizontal,
            Children = { _follow, new Border { Width = 8 }, copy, new Border { Width = 8 }, clear, new Border { Width = 8 }, folder }
        };
    }

    public string Title => TrExtension.Tr("Logs");

    public string Subtitle => TrExtension.Tr("What Netch and its cores reported, newest at the bottom");

    public FrameworkElement? Actions => _actions;

    public sealed record LogLine(string Time, string Level, Brush LevelBackground, Brush LevelForeground, string Message, string Raw);

    public void RefreshTelemetry()
    {
    }

    public void Refresh()
    {
        ReadNew();
    }

    void IPage.OnShown()
    {
        ReadNew();
        _timer.Start();
    }

    void IPage.OnHidden()
    {
        _timer.Stop();
    }

    private void ReadNew()
    {
        var file = Path.Combine(Global.NetchDir, Constants.LogFile);
        if (!File.Exists(file))
        {
            Apply();
            return;
        }

        try
        {
            using var stream = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            if (stream.Length < _position)
                _position = 0;

            if (stream.Length == _position && _all.Count > 0)
                return;

            stream.Seek(_position, SeekOrigin.Begin);
            using var reader = new StreamReader(stream, Encoding.UTF8);
            var text = reader.ReadToEnd();
            _position = stream.Length;

            foreach (var raw in text.Split('\n'))
            {
                var line = raw.TrimEnd('\r');
                if (line.Length == 0)
                    continue;

                var m = Header.Match(line);
                if (m.Success)
                {
                    var level = m.Groups["level"].Value;
                    var (bg, fg) = LevelBrushes(level);
                    _all.Add(new LogLine(m.Groups["time"].Value, Short(level), bg, fg, m.Groups["msg"].Value, line));
                    _revision++;
                }
                else if (_all.Count > 0)
                {
                    var prev = _all[^1];
                    _all[^1] = prev with { Message = prev.Message + "\n" + line, Raw = prev.Raw + "\n" + line };
                    _revision++;
                }
            }

            if (_all.Count > MaxLines)
            {
                _all.RemoveRange(0, _all.Count - MaxLines);
                _revision++;
            }
        }
        catch (IOException)
        {
            // locked for a moment; try again next tick
        }

        Apply();
    }

    private static string Short(string level) => level switch
    {
        "Verbose" => "VRB",
        "Debug" => "DBG",
        "Information" => "INF",
        "Warning" => "WRN",
        "Error" => "ERR",
        "Fatal" => "FTL",
        _ => level.Length > 3 ? level[..3].ToUpperInvariant() : level
    };

    private static (Brush Background, Brush Foreground) LevelBrushes(string level) => level switch
    {
        "Information" => (UiKit.Hex("#1E1B4B"), UiKit.Hex("#A5B4FC")),
        "Warning" => (UiKit.Hex("#451A03"), UiKit.Hex("#FCD34D")),
        "Error" or "Fatal" => (UiKit.Hex("#4C0519"), UiKit.Hex("#FDA4AF")),
        _ => (UiKit.Hex("#1E293B"), UiKit.Hex("#94A3B8"))
    };

    private IEnumerable<LogLine> Visible()
    {
        var query = Search.Text.Trim();
        var level = LevelInfo.IsChecked == true ? "INF" : LevelWarn.IsChecked == true ? "WRN" : LevelError.IsChecked == true ? "ERR" : null;
        return _all.Where(l =>
            (level == null || l.Level == level || (level == "ERR" && l.Level == "FTL")) &&
            (query.Length == 0 || l.Raw.Contains(query, StringComparison.OrdinalIgnoreCase)));
    }

    private void Apply()
    {
        var query = Search.Text.Trim();
        var level = LevelInfo.IsChecked == true ? "INF" : LevelWarn.IsChecked == true ? "WRN" : LevelError.IsChecked == true ? "ERR" : null;
        var key = $"{_revision}|{level}|{query}|{_all.Count}";
        if (key == _appliedKey)
            return;

        _appliedKey = key;
        var lines = Visible().ToList();
        Lines.ItemsSource = lines;
        CountLabel.Text = $"{lines.Count} / {_all.Count}";
        Empty.Visibility = lines.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
        if (_follow.IsChecked == true && lines.Count > 0)
            Lines.ScrollIntoView(lines[^1]);
    }

    private void Level_Checked(object sender, RoutedEventArgs e)
    {
        if (IsLoaded)
            Apply();
    }

    private void Search_Changed(object sender, TextChangedEventArgs e)
    {
        if (IsLoaded)
            Apply();
    }
}
