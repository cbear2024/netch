using System.Windows;
using System.Windows.Controls;
using Netch.Enums;
using Netch.Models.Modes;
using Netch.Models.Modes.ProcessMode;
using Netch.Utils;
using WpfButton = System.Windows.Controls.Button;
using WpfOrientation = System.Windows.Controls.Orientation;

namespace Netch.Ui.Pages;

[Fody.ConfigureAwait(true)]
public partial class RulesPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private readonly IAppBridge _bridge;
    private readonly StackPanel _actions;
    private Redirector? _selected;
    private bool _updating;
    private string _rulesKey = string.Empty;

    public RulesPage(IAppBridge bridge)
    {
        _bridge = bridge;
        InitializeComponent();
        ThemeManager.Changed += (_, _) => _rulesKey = string.Empty;

        var create = new WpfButton { Style = (Style)FindResource("AccentButton"), Content = TrExtension.Tr("New process mode"), Tag = UiKit.GlyphAdd };
        create.Click += (_, _) => _bridge.CreateProcessMode();
        _actions = new StackPanel { Orientation = WpfOrientation.Horizontal, Children = { create } };
    }

    public string Title => TrExtension.Tr("Process Rules");

    public string Subtitle => TrExtension.Tr("Which programs each process mode sends through the proxy");

    public FrameworkElement? Actions => _actions;

    public sealed record ModeRow(Redirector Mode, string Name, string Meta, FontWeight Weight, Visibility ActiveVisibility);

    public void RefreshTelemetry()
    {
    }

    public void Refresh()
    {
        var query = ModeSearch.Text.Trim();
        var allModes = _bridge.Modes.OfType<Redirector>().ToList();
        var current = _bridge.CurrentMode;
        var idle = _bridge.State is State.Waiting or State.Stopped;
        var rulesKey = $"{Global.Settings.Language}|{query}|{idle}|{current?.FullName}|" +
                       string.Join("|", allModes.Select(m => $"{m.FullName}:{m.i18NRemark}:{m.Handle.Count}:{m.Bypass.Count}"));
        if (rulesKey == _rulesKey)
            return;

        _rulesKey = rulesKey;
        var modes = allModes
            .Where(m => query.Length == 0 || m.i18NRemark.Contains(query, StringComparison.OrdinalIgnoreCase))
            .ToList();
        var rows = modes.Select(m =>
            {
                var inUse = ReferenceEquals(m, current);
                return new ModeRow(
                    m,
                    m.i18NRemark,
                    (inUse ? TrExtension.Tr("In use") + " · " : string.Empty) +
                    string.Format(TrExtension.Tr("{0} proxied · {1} bypassed"), m.Handle.Count, m.Bypass.Count),
                    inUse ? FontWeights.SemiBold : FontWeights.Normal,
                    inUse ? Visibility.Visible : Visibility.Collapsed);
            })
            .ToList();

        _updating = true;
        ModeList.ItemsSource = rows;
        _selected = rows.Select(r => r.Mode).FirstOrDefault(m => ReferenceEquals(m, _selected))
                    ?? current as Redirector
                    ?? rows.FirstOrDefault()?.Mode;
        ModeList.SelectedItem = rows.FirstOrDefault(r => ReferenceEquals(r.Mode, _selected));
        _updating = false;

        Empty.Visibility = allModes.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
        foreach (var child in ((Grid)Content).Children.OfType<FrameworkElement>().Where(c => c != Empty))
            child.Visibility = allModes.Count == 0 ? Visibility.Collapsed : Visibility.Visible;

        ShowDetail();
    }

    private void ShowDetail()
    {
        var mode = _selected;
        if (mode == null)
            return;

        var idle = _bridge.State is State.Waiting or State.Stopped;
        DetailName.Text = mode.i18NRemark;
        DetailFile.Text = mode.FullName;
        UseButton.IsEnabled = idle && !ReferenceEquals(mode, _bridge.CurrentMode);

        Flags.Children.Clear();
        void Flag(string text, bool? on)
        {
            var active = on ?? false;
            Flags.Children.Add(new Border
            {
                Style = (Style)FindResource(active ? "TagOn" : "TagOff"),
                Margin = new Thickness(0, 0, 6, 6),
                Padding = new Thickness(10, 3, 10, 3),
                Child = new TextBlock { Text = text, Style = (Style)FindResource("BadgeText"), Foreground = UiKit.Brush(active ? "Accent" : "Text3") }
            });
        }

        Flag("TCP", mode.FilterTCP ?? Global.Settings.Redirector.FilterTCP);
        Flag("UDP", mode.FilterUDP ?? Global.Settings.Redirector.FilterUDP);
        Flag("ICMP", mode.FilterICMP ?? Global.Settings.Redirector.FilterICMP);
        Flag("DNS", mode.FilterDNS ?? Global.Settings.Redirector.FilterDNS);
        Flag(TrExtension.Tr("Child processes"), mode.FilterParent ?? Global.Settings.Redirector.FilterParent);
        Flag(TrExtension.Tr("Loopback"), mode.FilterLoopback);
        Flag(TrExtension.Tr("LAN"), mode.FilterIntranet);

        HandleTitle.Text = string.Format(TrExtension.Tr("Proxied ({0})"), mode.Handle.Count);
        BypassTitle.Text = string.Format(TrExtension.Tr("Bypassed ({0})"), mode.Bypass.Count);
        ApplyFilters();
    }

    private void ApplyFilters()
    {
        if (_selected == null)
            return;

        static List<string> Match(IEnumerable<string> items, string filter) =>
            items.Where(i => filter.Length == 0 || i.Contains(filter, StringComparison.OrdinalIgnoreCase)).ToList();

        var handle = Match(_selected.Handle, HandleFilter.Text.Trim());
        var bypass = Match(_selected.Bypass, BypassFilter.Text.Trim());
        HandleList.ItemsSource = handle;
        BypassList.ItemsSource = bypass;
        HandleEmpty.Visibility = handle.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
        BypassEmpty.Visibility = bypass.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    private void SaveSelectedMode()
    {
        if (_selected == null)
            return;

        try
        {
            _selected.WriteFile();
            Refresh();
            ShellView.Current?.ShowToast(TrExtension.Tr("Mode updated successfully"));
        }
        catch
        {
            // ignore write error
        }
    }

    private void AddHandle_Click(object sender, RoutedEventArgs e)
    {
        var rule = QuickRuleInput.Text.Trim();
        if (_selected == null || string.IsNullOrWhiteSpace(rule))
            return;

        if (!_selected.Handle.Contains(rule))
        {
            _selected.Handle.Add(rule);
            QuickRuleInput.Text = string.Empty;
            SaveSelectedMode();
        }
    }

    private void AddBypass_Click(object sender, RoutedEventArgs e)
    {
        var rule = QuickRuleInput.Text.Trim();
        if (_selected == null || string.IsNullOrWhiteSpace(rule))
            return;

        if (!_selected.Bypass.Contains(rule))
        {
            _selected.Bypass.Add(rule);
            QuickRuleInput.Text = string.Empty;
            SaveSelectedMode();
        }
    }

    private void RemoveHandle_Click(object sender, RoutedEventArgs e)
    {
        if (_selected != null && sender is FrameworkElement { DataContext: string rule })
        {
            _selected.Handle.Remove(rule);
            SaveSelectedMode();
        }
    }

    private void RemoveBypass_Click(object sender, RoutedEventArgs e)
    {
        if (_selected != null && sender is FrameworkElement { DataContext: string rule })
        {
            _selected.Bypass.Remove(rule);
            SaveSelectedMode();
        }
    }

    private void ModeSearch_Changed(object sender, TextChangedEventArgs e)
    {
        if (IsLoaded && !_updating)
            Refresh();
    }

    private void ModeList_Changed(object sender, SelectionChangedEventArgs e)
    {
        if (_updating || ModeList.SelectedItem is not ModeRow row)
            return;

        _selected = row.Mode;
        ShowDetail();
    }

    private void Filter_Changed(object sender, TextChangedEventArgs e)
    {
        if (IsLoaded)
            ApplyFilters();
    }

    private void Use_Click(object sender, RoutedEventArgs e)
    {
        if (_selected != null)
        {
            _bridge.CurrentMode = _selected;
            ShellView.Current?.ShowToast(string.Format(TrExtension.Tr("Using {0}"), _selected.i18NRemark));
        }
    }

    private void Edit_Click(object sender, RoutedEventArgs e)
    {
        if (_selected != null)
            _bridge.EditMode(_selected);
    }
}
