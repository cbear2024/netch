using System.Windows;
using System.Windows.Markup;
using System.Windows.Media;
using Brush = System.Windows.Media.Brush;
using System.Windows.Media.Imaging;
using Netch.Utils;
using WpfColor = System.Windows.Media.Color;

namespace Netch.Ui;

/// <summary><c>{ui:Tr Server}</c>: the English key through Netch's own translation table.</summary>
[MarkupExtensionReturnType(typeof(string))]
public sealed class TrExtension : MarkupExtension
{
    public TrExtension()
    {
    }

    public TrExtension(string key)
    {
        Key = key;
    }

    public string Key { get; set; } = string.Empty;

    public override object ProvideValue(IServiceProvider serviceProvider)
    {
        return Tr(Key);
    }

    public static string Tr(string key)
    {
        return i18N.Translate(key);
    }
}

/// <summary>A page of the modern interface: title, subtitle, actions in the page header, and a refresh hook.</summary>
public interface IPage
{
    string Title { get; }

    string Subtitle { get; }

    /// <summary>Buttons shown at the right of the page header, or null.</summary>
    FrameworkElement? Actions { get; }

    /// <summary>Re-read everything from the bridge.</summary>
    void Refresh();

    /// <summary>The page became the visible one.</summary>
    void OnShown()
    {
    }

    /// <summary>The page stopped being the visible one.</summary>
    void OnHidden()
    {
    }
}

/// <summary>Optional fast-path for pages that can update status/latency/http/nat text without rebuilding lists or dropdowns.</summary>
public interface ITelemetryPage
{
    void RefreshTelemetry();
}

/// <summary>Shared look-ups for pages: brushes from the theme, Fluent/MDL2 glyphs, region tags, formatting.</summary>
public static class UiKit
{
    // Universally supported Segoe Fluent Icons / Segoe MDL2 Assets codepoints (Windows 10 & 11)
    public const string GlyphHome = "\uE80F";
    public const string GlyphNodes = "\uE968";
    public const string GlyphModes = "\uE945";
    public const string GlyphRules = "\uE8FD";
    public const string GlyphMonitor = "\uE9D9";
    public const string GlyphLogs = "\uE756";
    public const string GlyphSettings = "\uE713";
    public const string GlyphAdd = "\uE710";
    public const string GlyphPaste = "\uE77F";
    public const string GlyphSync = "\uE895";
    public const string GlyphSpeed = "\uEC4A";
    public const string GlyphEdit = "\uE70F";
    public const string GlyphDelete = "\uE74D";
    public const string GlyphCopy = "\uE8C8";
    public const string GlyphLink = "\uE71B";
    public const string GlyphMore = "\uE712";
    public const string GlyphCheck = "\uE73E";
    public const string GlyphFolder = "\uE8B7";
    public const string GlyphRefresh = "\uE72C";
    public const string GlyphPower = "\uE7E8";
    public const string GlyphInfo = "\uE946";
    public const string GlyphGlobe = "\uE774";
    public const string GlyphShield = "\uEA18";
    public const string GlyphApp = "\uE71D";
    public const string GlyphRoute = "\uE8F1";
    public const string GlyphShare = "\uE72D";
    public const string GlyphPlay = "\uE768";
    public const string GlyphTools = "\uE90F";
    public const string GlyphHelp = "\uE897";
    public const string GlyphExit = "\uE7E8";
    public const string GlyphSearch = "\uE721";
    public const string GlyphChevron = "\uE70D";
    public const string GlyphChevronRight = "\uE76C";
    public const string GlyphLanguage = "\uE775";
    public const string GlyphDns = "\uE968";
    public const string GlyphCode = "\uE943";
    public const string GlyphStar = "\uE734";
    public const string GlyphStarFill = "\uE735";
    public const string GlyphPort = "\uE839";
    public const string GlyphTraffic = "\uE8CB";
    public const string GlyphWarning = "\uE7BA";
    public const string GlyphScrollDown = "\uE74B";
    public const string GlyphConsole = "\uE756";
    public const string GlyphSun = "\uE706";
    public const string GlyphMoon = "\uE708";
    public const string GlyphBolt = "\uE945";
    public const string GlyphSort = "\uE8CB";
    public const string GlyphClose = "\uE711";
    public const string GlyphSave = "\uE74E";
    public const string GlyphClock = "\uE823";
    public const string GlyphMinimize = "\uE921";
    public const string GlyphMaximize = "\uE922";
    public const string GlyphRestore = "\uE923";

    /// <summary>A brush of the active palette (light or dark).</summary>
    public static Brush Brush(string key) => (Brush)(System.Windows.Application.Current?.TryFindResource(key) ?? System.Windows.Media.Brushes.Transparent);

    /// <summary>Latency colour: green below 120 ms, amber up to 300 ms, red above, grey when untested.</summary>
    public static Brush DelayBrush(int delay) => delay switch
    {
        > 300 => Brush("Danger"),
        >= 120 => Brush("Warning"),
        >= 0 => Brush("Success"),
        -1 => Brush("Text3"),
        _ => Brush("Danger")
    };

    /// <summary>Background and foreground brushes for a latency pill badge.</summary>
    public static (Brush Background, Brush Foreground, Brush Border) DelayPillBrushes(int delay) => delay switch
    {
        > 300 => (Brush("DangerSoft"), Brush("Danger"), Brush("DangerBorder")),
        >= 120 => (Brush("WarningSoft"), Brush("Warning"), Brush("WarningBorder")),
        >= 0 => (Brush("SuccessSoft"), Brush("Success"), Brush("SuccessBorder")),
        -1 => (Brush("Layer2"), Brush("Text3"), Brush("Stroke")),
        _ => (Brush("DangerSoft"), Brush("Danger"), Brush("DangerBorder"))
    };

    private static readonly string[] Units = { "B", "KB", "MB", "GB", "TB" };

    /// <summary>Bytes per second as "0.00 KB/s" (never shorter than KB, two decimals).</summary>
    public static string Rate(double bytesPerSecond) => Size(bytesPerSecond) + "/s";

    /// <summary>Bytes as "0.00 KB", "12.40 MB".</summary>
    public static string Size(double bytes)
    {
        var value = Math.Max(0, bytes) / 1024;
        var unit = 1;
        while (value >= 1024 && unit < Units.Length - 1)
        {
            value /= 1024;
            unit++;
        }

        return $"{value:0.00} {Units[unit]}";
    }

    /// <summary>Semantic colours per protocol for the type badge (background, text), tuned per theme.</summary>
    public static (Brush Background, Brush Foreground) ProtocolBrushes(string shortName)
    {
        var dark = ThemeManager.IsDark;
        var (lb, lf, db, df) = shortName.ToUpperInvariant() switch
        {
            "TR" or "TROJAN" => ("#F3E8FF", "#7E22CE", "#2E1065", "#D8B4FE"),
            "VL" or "VLESS" => ("#E0E7FF", "#4338CA", "#1E1B4B", "#A5B4FC"),
            "V2" or "VMESS" => ("#CCFBF1", "#0F766E", "#042F2E", "#5EEAD4"),
            "SS" or "SSR" => ("#FCE7F3", "#BE185D", "#500724", "#F9A8D4"),
            "HY2" or "HYSTERIA2" => ("#FFEDD5", "#C2410C", "#431407", "#FDBA74"),
            "TUIC" => ("#CFFAFE", "#0E7490", "#083344", "#67E8F9"),
            "WG" or "WIREGUARD" => ("#DCFCE7", "#15803D", "#052E16", "#86EFAC"),
            "ANYTLS" or "NAIVE" or "MASQUE" => ("#FEF3C7", "#B45309", "#422006", "#FCD34D"),
            _ => ("#F1F5F9", "#475569", "#1E293B", "#CBD5E1")
        };

        return dark ? (Hex(db), Hex(df)) : (Hex(lb), Hex(lf));
    }

    public static Brush Hex(string hex)
    {
        var b = new SolidColorBrush((WpfColor)System.Windows.Media.ColorConverter.ConvertFromString(hex));
        b.Freeze();
        return b;
    }

    private static readonly (string[] Keywords, string Code)[] RegionRules =
    {
        (new[] { "香港", "HK", "Hong Kong", "HongKong", "🇭🇰" }, "HK"),
        (new[] { "台湾", "台灣", "台北", "TW", "Taiwan", "Taipei", "🇹🇼" }, "TW"),
        (new[] { "日本", "东京", "大阪", "JP", "Japan", "Tokyo", "Osaka", "🇯🇵" }, "JP"),
        (new[] { "新加坡", "狮城", "SG", "Singapore", "🇸🇬" }, "SG"),
        (new[] { "美国", "美國", "洛杉矶", "硅谷", "西雅图", "圣何塞", "纽约", "US", "USA", "United States", "🇺🇸" }, "US"),
        (new[] { "韩国", "韓國", "首尔", "KR", "Korea", "Seoul", "🇰🇷" }, "KR"),
        (new[] { "英国", "英國", "伦敦", "UK", "GB", "Britain", "London", "🇬🇧" }, "GB"),
        (new[] { "德国", "德國", "法兰克福", "DE", "Germany", "Frankfurt", "🇩🇪" }, "DE"),
        (new[] { "法国", "法國", "巴黎", "FR", "France", "Paris", "🇫🇷" }, "FR"),
        (new[] { "俄罗斯", "莫斯科", "伯力", "RU", "Russia", "🇷🇺" }, "RU"),
        (new[] { "加拿大", "多伦多", "温哥华", "CA", "Canada", "🇨🇦" }, "CA"),
        (new[] { "澳大利亚", "澳洲", "悉尼", "AU", "Australia", "Sydney", "🇦🇺" }, "AU"),
        (new[] { "荷兰", "阿姆斯特丹", "NL", "Netherlands", "🇳🇱" }, "NL"),
        (new[] { "印度", "孟买", "IN", "India", "🇮🇳" }, "IN"),
        (new[] { "土耳其", "伊斯坦布尔", "TR", "Turkey", "🇹🇷" }, "TR"),
        (new[] { "马来西亚", "大马", "MY", "Malaysia", "🇲🇾" }, "MY"),
        (new[] { "泰国", "曼谷", "TH", "Thailand", "🇹🇭" }, "TH"),
        (new[] { "越南", "VN", "Vietnam", "🇻🇳" }, "VN"),
        (new[] { "菲律宾", "PH", "Philippines", "🇵🇭" }, "PH"),
        (new[] { "印尼", "印度尼西亚", "ID", "Indonesia", "🇮🇩" }, "ID"),
        (new[] { "巴西", "圣保罗", "BR", "Brazil", "🇧🇷" }, "BR"),
        (new[] { "阿根廷", "AR", "Argentina", "🇦🇷" }, "AR")
    };

    /// <summary>Infers a 2-letter region tag (e.g. HK, JP, US, SG, TW, KR, or GL) from a server remark.</summary>
    public static string ExtractRegion(string? remark)
    {
        if (string.IsNullOrWhiteSpace(remark))
            return "GL";

        foreach (var (keywords, code) in RegionRules)
        {
            foreach (var kw in keywords)
            {
                if (kw.Length <= 2 && char.IsAsciiLetter(kw[0]))
                {
                    // Match 2-letter ASCII code only when bounded by non-letters
                    var idx = remark.IndexOf(kw, StringComparison.OrdinalIgnoreCase);
                    while (idx >= 0)
                    {
                        var leftOk = idx == 0 || !char.IsAsciiLetter(remark[idx - 1]);
                        var rightOk = idx + kw.Length >= remark.Length || !char.IsAsciiLetter(remark[idx + kw.Length]);
                        if (leftOk && rightOk)
                            return code;
                        idx = remark.IndexOf(kw, idx + 1, StringComparison.OrdinalIgnoreCase);
                    }
                }
                else if (remark.Contains(kw, StringComparison.OrdinalIgnoreCase))
                {
                    return code;
                }
            }
        }

        return "GL";
    }

    public static string DelayText(int delay) => delay switch
    {
        >= 0 and < 1000 => $"{delay} ms",
        >= 1000 => TrExtension.Tr("Timeout"),
        -1 => "—",
        _ => TrExtension.Tr("Timeout")
    };

    /// <summary>Strips "Label: " prefixes from the old status texts ("HTTP: 42ms" → "42ms").</summary>
    public static string ValueOf(string text)
    {
        if (string.IsNullOrWhiteSpace(text))
            return "—";

        var i = text.IndexOfAny(new[] { ':', '：' });
        var value = i >= 0 ? text[(i + 1)..].Trim() : text.Trim();
        return string.IsNullOrEmpty(value) ? "—" : value;
    }

    public static ImageSource AppLogo()
    {
        using var bitmap = Properties.Resources.Netch;
        using var stream = new MemoryStream();
        bitmap.Save(stream, System.Drawing.Imaging.ImageFormat.Png);
        stream.Position = 0;
        var image = new BitmapImage();
        image.BeginInit();
        image.CacheOption = BitmapCacheOption.OnLoad;
        image.StreamSource = stream;
        image.EndInit();
        image.Freeze();
        return image;
    }

    public static WpfColor WithAlpha(WpfColor c, byte a) => WpfColor.FromArgb(a, c.R, c.G, c.B);
}

/// <summary>
///     Loads the component styles and the light or dark palette into the WPF application, follows the Windows
///     app theme by default, and supports live manual toggling between Dark, Light, and System Auto.
/// </summary>
public static class ThemeManager
{
    private static readonly ResourceDictionary Styles = Load("Theme.xaml");
    private static readonly ResourceDictionary DarkPalette = Load("Palette.Dark.xaml");
    private static readonly ResourceDictionary LightPalette = Load("Palette.Light.xaml");
    private static ResourceDictionary? _active;

    /// <summary>Raised after the palette was swapped; code-built elements re-read their brushes.</summary>
    public static event EventHandler? Changed;

    public static bool IsDark => ReferenceEquals(_active, DarkPalette);

    /// <summary>Null = follow Windows system theme; true = forced Dark; false = forced Light.</summary>
    public static bool? OverrideMode => Forms.Theme.AppTheme.DarkOverride;

    private static ResourceDictionary Load(string file) => new()
    {
        Source = new Uri($"pack://application:,,,/Netch;component/Ui/{file}", UriKind.Absolute)
    };

    /// <summary>Installs styles and the palette that matches Windows. Safe to call more than once.</summary>
    public static void Install()
    {
        var app = System.Windows.Application.Current;
        if (app == null || _active != null)
            return;

        _active = Forms.Theme.AppTheme.IsDark ? DarkPalette : LightPalette;
        app.Resources.MergedDictionaries.Add(_active);
        app.Resources.MergedDictionaries.Add(Styles);

#pragma warning disable VSTHRD001, VSTHRD110
        Forms.Theme.AppTheme.ModeChanged += (_, _) => app.Dispatcher.BeginInvoke(() => Apply(Forms.Theme.AppTheme.IsDark));
#pragma warning restore VSTHRD001, VSTHRD110
    }

    /// <summary>Toggles between Dark and Light mode directly from the UI.</summary>
    public static void Toggle()
    {
        SetOverride(!IsDark);
    }

    /// <summary>Sets theme override: null for System Auto, true for Dark, false for Light.</summary>
    public static void SetOverride(bool? darkOverride)
    {
        Forms.Theme.AppTheme.SetDarkOverride(darkOverride);
        Apply(Forms.Theme.AppTheme.IsDark);
    }

    public static void Apply(bool dark)
    {
        var app = System.Windows.Application.Current;
        var next = dark ? DarkPalette : LightPalette;
        if (app == null || ReferenceEquals(next, _active))
            return;

        var dictionaries = app.Resources.MergedDictionaries;
        var index = _active == null ? 0 : dictionaries.IndexOf(_active);
        if (index >= 0 && _active != null)
            dictionaries[index] = next;
        else
            dictionaries.Insert(0, next);

        _active = next;
        Changed?.Invoke(null, EventArgs.Empty);
    }
}

/// <summary>
///     Throughput of the last 60 seconds and session uptime, derived from the running total the core reports.
/// </summary>
public sealed class TrafficHistory
{
    public const int Window = 60;
    private readonly Queue<double> _rates = new();
    private ulong? _last;
    private DateTime _lastAt;
    private DateTime? _connectedSince;

    public TrafficHistory(IAppBridge bridge)
    {
        if (bridge.State == Enums.State.Started)
            _connectedSince = DateTime.UtcNow;

        bridge.BandwidthSampled += total =>
        {
            var now = DateTime.UtcNow;
            _connectedSince ??= now;
            if (_last is { } last && total >= last)
            {
                var rate = (total - last) / Math.Max(0.2, (now - _lastAt).TotalSeconds);
                _rates.Enqueue(rate);
                if (rate > Peak)
                    Peak = rate;
                while (_rates.Count > Window)
                    _rates.Dequeue();
            }

            _last = total;
            _lastAt = now;
            Total = total;
            Updated?.Invoke(this, EventArgs.Empty);
        };

        bridge.Changed += (_, _) =>
        {
            if (bridge.State == Enums.State.Started)
            {
                _connectedSince ??= DateTime.UtcNow;
            }
            else if (bridge.State is Enums.State.Stopped or Enums.State.Waiting)
            {
                _last = null;
                _connectedSince = null;
                Total = 0;
                Peak = 0;
                _rates.Clear();
            }
        };
    }

    /// <summary>Bytes per second, oldest first.</summary>
    public double[] Rates => _rates.ToArray();

    public double Current => _rates.Count == 0 ? 0 : _rates.Last();

    public double Peak { get; private set; }

    public double Average => _rates.Count == 0 ? 0 : _rates.Average();

    /// <summary>Bytes moved since connecting.</summary>
    public ulong Total { get; private set; }

    public TimeSpan Uptime => _connectedSince is { } since ? DateTime.UtcNow - since : TimeSpan.Zero;

    public string UptimeText => _connectedSince is { } since ? (DateTime.UtcNow - since).ToString(@"hh\:mm\:ss") : "00:00:00";

    public event EventHandler? Updated;
}

/// <summary>Draws a rate series as a smooth Catmull-Rom Bezier curve with a soft gradient area under it.</summary>
public static class Sparkline
{
    public static double Draw(System.Windows.Shapes.Path line, System.Windows.Shapes.Path area, FrameworkElement? tipDot,
        double width, double height, double[] values, int window = TrafficHistory.Window)
    {
        if (values.Length < 2 || width <= 0 || height <= 0)
        {
            line.Data = null;
            area.Data = null;
            if (tipDot != null)
                tipDot.Visibility = Visibility.Collapsed;
            return 0;
        }

        const double topPad = 4;
        const double bottomPad = 2;
        var usableHeight = Math.Max(4, height - topPad - bottomPad);
        var peak = Math.Max(values.Max() * 1.15, 1024);
        var step = width / (window - 1);
        var offset = (window - values.Length) * step;

        var pts = new System.Windows.Point[values.Length];
        for (var i = 0; i < values.Length; i++)
        {
            var x = offset + i * step;
            var y = topPad + usableHeight - (values[i] / peak) * usableHeight;
            pts[i] = new System.Windows.Point(x, Math.Clamp(y, topPad, height - bottomPad));
        }

        var bezierPoints = new PointCollection((pts.Length - 1) * 3);
        for (var i = 0; i < pts.Length - 1; i++)
        {
            var p0 = pts[i == 0 ? 0 : i - 1];
            var p1 = pts[i];
            var p2 = pts[i + 1];
            var p3 = pts[i + 2 < pts.Length ? i + 2 : pts.Length - 1];

            var c1x = p1.X + (p2.X - p0.X) / 6.0;
            var c1y = Math.Clamp(p1.Y + (p2.Y - p0.Y) / 6.0, topPad, height - bottomPad);
            var c2x = p2.X - (p3.X - p1.X) / 6.0;
            var c2y = Math.Clamp(p2.Y - (p3.Y - p1.Y) / 6.0, topPad, height - bottomPad);

            bezierPoints.Add(new System.Windows.Point(c1x, c1y));
            bezierPoints.Add(new System.Windows.Point(c2x, c2y));
            bezierPoints.Add(p2);
        }

        var lineFigure = new PathFigure { StartPoint = pts[0], IsClosed = false };
        lineFigure.Segments.Add(new PolyBezierSegment(bezierPoints, true));
        var lineGeo = new PathGeometry(new[] { lineFigure });
        lineGeo.Freeze();
        line.Data = lineGeo;

        var areaFigure = new PathFigure { StartPoint = new System.Windows.Point(pts[0].X, height), IsClosed = true };
        areaFigure.Segments.Add(new LineSegment(pts[0], false));
        areaFigure.Segments.Add(new PolyBezierSegment(bezierPoints, false));
        areaFigure.Segments.Add(new LineSegment(new System.Windows.Point(pts[^1].X, height), false));
        var areaGeo = new PathGeometry(new[] { areaFigure });
        areaGeo.Freeze();
        area.Data = areaGeo;

        if (tipDot != null)
        {
            tipDot.Visibility = Visibility.Visible;
            var last = pts[^1];
            System.Windows.Controls.Canvas.SetLeft(tipDot, last.X - tipDot.Width / 2.0);
            System.Windows.Controls.Canvas.SetTop(tipDot, last.Y - tipDot.Height / 2.0);
        }

        return peak;
    }
}
