using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using Netch.Enums;
using Netch.Models.Modes;
using Netch.Models.Modes.ProcessMode;
using TunModeModel = Netch.Models.Modes.TunMode.TunMode;
using WpfButton = System.Windows.Controls.Button;
using WpfContextMenu = System.Windows.Controls.ContextMenu;
using WpfHorizontalAlignment = System.Windows.HorizontalAlignment;
using WpfMenuItem = System.Windows.Controls.MenuItem;
using WpfOrientation = System.Windows.Controls.Orientation;

namespace Netch.Ui.Pages;

[Fody.ConfigureAwait(true)]
public partial class ModesPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private readonly IAppBridge _bridge;
    private readonly ShellView _shell;
    private readonly StackPanel _actions;
    private string _modesKey = string.Empty;

    public ModesPage(IAppBridge bridge, ShellView shell)
    {
        _bridge = bridge;
        _shell = shell;
        InitializeComponent();
        ThemeManager.Changed += (_, _) => _modesKey = string.Empty;

        var process = new WpfButton { Style = (Style)FindResource("AccentButton"), Content = TrExtension.Tr("New process mode"), Tag = UiKit.GlyphAdd };
        process.Click += (_, _) => _bridge.CreateProcessMode();
        var route = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("New route rule"), Tag = UiKit.GlyphRoute };
        route.Click += (_, _) => _bridge.CreateRouteMode();
        var reload = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Reload"), Tag = UiKit.GlyphRefresh };
        reload.Click += (_, _) =>
        {
            _bridge.ReloadModes();
            ShellView.Current?.ShowToast(TrExtension.Tr("Reload"));
        };
        _actions = new StackPanel
        {
            Orientation = WpfOrientation.Horizontal,
            Children = { reload, new Border { Width = 8 }, route, new Border { Width = 8 }, process }
        };
    }

    public string Title => TrExtension.Tr("Proxy Modes");

    public string Subtitle => TrExtension.Tr("Choose how traffic is captured: per process, through a virtual adapter, or shared on the LAN");

    public FrameworkElement? Actions => _actions;

    public static int RuleCount(Mode mode) => mode switch
    {
        Redirector p => p.Handle.Count + p.Bypass.Count,
        TunModeModel t => t.Handle.Count + t.Bypass.Count,
        _ => 0
    };

    public static (string Name, string Description, string Glyph) Describe(ModeType type) => type switch
    {
        ModeType.ProcessMode => (TrExtension.Tr("Process mode"), TrExtension.Tr("Captures the traffic of chosen programs and their child processes"), UiKit.GlyphApp),
        ModeType.TunMode => (TrExtension.Tr("TUN mode"), TrExtension.Tr("A virtual network adapter routes traffic by address rules"), UiKit.GlyphRoute),
        ModeType.ShareMode => (TrExtension.Tr("Share mode"), TrExtension.Tr("Proxies other devices on the local network"), UiKit.GlyphShare),
        _ => (type.ToString(), string.Empty, UiKit.GlyphModes)
    };

    public void RefreshTelemetry()
    {
    }

    public void Refresh()
    {
        var current = _bridge.CurrentMode;
        var idle = _bridge.State is State.Waiting or State.Stopped;
        var query = SearchBox.Text.Trim();

        ModeType? filterType = TypeProcess?.IsChecked == true ? ModeType.ProcessMode
            : TypeTun?.IsChecked == true ? ModeType.TunMode
            : TypeShare?.IsChecked == true ? ModeType.ShareMode
            : null;

        var modesKey = $"{Global.Settings.Language}|{idle}|{filterType}|{query}|{current?.FullName}|" +
                       string.Join("|", _bridge.Modes.Select(m => $"{m.FullName}:{m.i18NRemark}:{RuleCount(m)}"));
        if (modesKey == _modesKey)
            return;

        _modesKey = modesKey;
        Sections.Children.Clear();

        if (_bridge.Modes.Count == 0)
        {
            SummaryText.Text = "0 / 0";
            Sections.Children.Add(EmptyState(TrExtension.Tr("No modes yet"), TrExtension.Tr("Create a process mode or a route rule, or reload the mode folder.")));
            return;
        }

        var matching = _bridge.Modes
            .Where(m => filterType == null || m.Type == filterType)
            .Where(m => query.Length == 0 || m.i18NRemark.Contains(query, StringComparison.OrdinalIgnoreCase) ||
                        Path.GetFileName(m.FullName).Contains(query, StringComparison.OrdinalIgnoreCase))
            .ToList();

        SummaryText.Text = $"{matching.Count} / {_bridge.Modes.Count}";

        if (matching.Count == 0)
        {
            Sections.Children.Add(EmptyState(TrExtension.Tr("No mode matches"), TrExtension.Tr("Try another name or clear the filter.")));
            return;
        }

        var groups = matching
            .GroupBy(m => m.Type)
            .OrderBy(g => g.Key)
            .ToList();

        var first = true;
        foreach (var group in groups)
        {
            var modes = group.ToList();
            var (name, description, glyph) = Describe(group.Key);

            var titleRow = new StackPanel
            {
                Orientation = WpfOrientation.Horizontal,
                Children =
                {
                    new TextBlock { Text = name, Style = (Style)FindResource("SectionTitle"), VerticalAlignment = VerticalAlignment.Center },
                    new Border
                    {
                        Style = (Style)FindResource("TagOn"),
                        Margin = new Thickness(10, 0, 0, 0),
                        Padding = new Thickness(7, 1, 7, 1),
                        Child = new TextBlock { Text = modes.Count.ToString(), Style = (Style)FindResource("Mono"), FontSize = 11, Foreground = UiKit.Brush("Accent") }
                    }
                }
            };

            var header = new StackPanel
            {
                Margin = new Thickness(0, first ? 0 : 20, 0, 12),
                Children =
                {
                    titleRow,
                    new TextBlock { Text = description, Style = (Style)FindResource("Caption"), Margin = new Thickness(0, 3, 0, 0) }
                }
            };
            Sections.Children.Add(header);
            first = false;

            var grid = new UniformGrid { Columns = 3, Margin = new Thickness(-6, 0, -6, 0) };
            foreach (var mode in modes)
                grid.Children.Add(ModeCard(mode, glyph, ReferenceEquals(mode, current), idle));

            Sections.Children.Add(grid);
        }
    }

    private StackPanel EmptyState(string title, string hint)
    {
        return new StackPanel
        {
            HorizontalAlignment = WpfHorizontalAlignment.Center,
            Margin = new Thickness(0, 64, 0, 0),
            Children =
            {
                new TextBlock { Text = UiKit.GlyphModes, Style = (Style)FindResource("EmptyGlyph") },
                new TextBlock { Text = title, Style = (Style)FindResource("SectionTitle"), HorizontalAlignment = WpfHorizontalAlignment.Center, Margin = new Thickness(0, 14, 0, 4) },
                new TextBlock { Text = hint, Style = (Style)FindResource("Caption"), HorizontalAlignment = WpfHorizontalAlignment.Center }
            }
        };
    }

    private WpfButton ModeCard(Mode mode, string glyph, bool inUse, bool idle)
    {
        var grid = new Grid();
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });

        var icon = new Border
        {
            Width = 38, Height = 38, CornerRadius = new CornerRadius(10),
            Background = UiKit.Brush(inUse ? "AccentSoft" : "Layer2"),
            BorderBrush = UiKit.Brush(inUse ? "AccentBorder" : "Stroke"),
            BorderThickness = new Thickness(1),
            Child = new TextBlock
            {
                Text = glyph, Style = (Style)FindResource("Icon"), Foreground = UiKit.Brush(inUse ? "Accent" : "IconMuted"),
                HorizontalAlignment = WpfHorizontalAlignment.Center
            }
        };
        Grid.SetRowSpan(icon, 2);
        grid.Children.Add(icon);

        var title = new TextBlock { Text = mode.i18NRemark, Style = (Style)FindResource("Body"), FontWeight = FontWeights.SemiBold, Margin = new Thickness(12, 0, 8, 0) };
        Grid.SetColumn(title, 1);
        grid.Children.Add(title);

        var metaText = mode switch
        {
            Redirector p => string.Format(TrExtension.Tr("{0} proxied · {1} bypassed"), p.Handle.Count, p.Bypass.Count),
            TunModeModel t => string.Format(TrExtension.Tr("{0} proxied · {1} bypassed"), t.Handle.Count, t.Bypass.Count),
            _ => Path.GetFileName(mode.FullName)
        };
        var rules = new TextBlock
        {
            Text = metaText,
            Style = (Style)FindResource("Mono"),
            FontSize = 11.5,
            Margin = new Thickness(12, 4, 8, 0)
        };
        Grid.SetColumn(rules, 1);
        Grid.SetRow(rules, 1);
        grid.Children.Add(rules);

        var tag = new Border
        {
            Style = (Style)FindResource(inUse ? "TagOn" : "TagOff"),
            Margin = new Thickness(0),
            Background = UiKit.Brush(inUse ? "SuccessSoft" : "Layer2"),
            BorderBrush = UiKit.Brush(inUse ? "SuccessBorder" : "Stroke"),
            Child = new TextBlock
            {
                Text = TrExtension.Tr(inUse ? "In use" : "Idle"),
                Style = (Style)FindResource("BadgeText"),
                Foreground = UiKit.Brush(inUse ? "Success" : "Text3")
            }
        };
        Grid.SetColumn(tag, 2);
        grid.Children.Add(tag);

        var edit = new WpfButton { Style = (Style)FindResource("IconButton"), Tag = UiKit.GlyphEdit, Height = 28, Width = 28, ToolTip = TrExtension.Tr("Edit") };
        edit.Click += (_, e) =>
        {
            e.Handled = true;
            if (mode.Type == ModeType.ProcessMode)
                _shell.Navigate("rules");
            else
                _bridge.EditMode(mode);
        };
        var more = new WpfButton { Style = (Style)FindResource("IconButton"), Tag = UiKit.GlyphMore, Height = 28, Width = 28, ToolTip = TrExtension.Tr("More") };
        var openEditor = new WpfMenuItem { Header = TrExtension.Tr("Open editor"), Tag = UiKit.GlyphEdit };
        openEditor.Click += (_, _) => _bridge.EditMode(mode);
        var delete = new WpfMenuItem { Header = TrExtension.Tr("Delete"), Tag = UiKit.GlyphDelete, IsEnabled = idle };
        delete.Click += (_, _) => _bridge.DeleteMode(mode);
        more.Click += (_, e) =>
        {
            e.Handled = true;
            new WpfContextMenu { PlacementTarget = more, Placement = PlacementMode.Bottom, Items = { openEditor, delete }, IsOpen = true };
        };
        var actions = new StackPanel
        {
            Orientation = WpfOrientation.Horizontal,
            Style = (Style)FindResource("HoverReveal"),
            HorizontalAlignment = WpfHorizontalAlignment.Right,
            VerticalAlignment = VerticalAlignment.Bottom,
            Margin = new Thickness(0, 0, -6, -6),
            Children = { edit, more }
        };
        Grid.SetColumn(actions, 2);
        Grid.SetRow(actions, 1);
        grid.Children.Add(actions);

        var card = new WpfButton
        {
            Style = (Style)FindResource(inUse ? "CardButtonSelected" : "CardButton"),
            Height = 86,
            Margin = new Thickness(6, 0, 6, 12),
            Padding = new Thickness(16, 0, 16, 0),
            Content = grid,
            ToolTip = $"{mode.i18NRemark}\n{Path.GetFileName(mode.FullName)}" + (idle ? string.Empty : $"\n{TrExtension.Tr("Disconnect to switch modes")}")
        };
        card.Click += (_, _) =>
        {
            if (!inUse && idle)
            {
                _bridge.CurrentMode = mode;
                ShellView.Current?.ShowToast(string.Format(TrExtension.Tr("Using {0}"), mode.i18NRemark));
            }
        };
        return card;
    }

    private void Type_Changed(object sender, RoutedEventArgs e)
    {
        if (IsLoaded)
            Refresh();
    }

    private void Search_Changed(object sender, TextChangedEventArgs e)
    {
        if (IsLoaded)
            Refresh();
    }
}
