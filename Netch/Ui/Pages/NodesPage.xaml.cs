using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using Brush = System.Windows.Media.Brush;
using Microsoft.VisualStudio.Threading;
using Netch.Enums;
using Netch.Models;
using Netch.Utils;
using WpfButton = System.Windows.Controls.Button;
using WpfContextMenu = System.Windows.Controls.ContextMenu;
using WpfKeyEventArgs = System.Windows.Input.KeyEventArgs;
using WpfMenuItem = System.Windows.Controls.MenuItem;
using WpfOrientation = System.Windows.Controls.Orientation;

namespace Netch.Ui.Pages;

[Fody.ConfigureAwait(true)]
public partial class NodesPage : System.Windows.Controls.UserControl, IPage, ITelemetryPage
{
    private const string AllGroups = "\0all";
    private readonly IAppBridge _bridge;
    private readonly StackPanel _actions;
    private string _group = AllGroups;
    private string _groupKey = string.Empty;
    private string _rowsKey = string.Empty;
    private bool _updating;

    public NodesPage(IAppBridge bridge)
    {
        _bridge = bridge;
        InitializeComponent();
        _actions = BuildActions();
        ThemeManager.Changed += (_, _) =>
        {
            _groupKey = string.Empty;
            _rowsKey = string.Empty;
        };
    }

    public string Title => TrExtension.Tr("Nodes");

    public string Subtitle => TrExtension.Tr("All servers from manual entries and subscriptions");

    public FrameworkElement? Actions => _actions;

    public sealed record GroupRow(string Key, string Name, int Count);

    public sealed class NodeRow
    {
        public required Server Server { get; init; }
        public required string Region { get; init; }
        public required string Name { get; init; }
        public required string Type { get; init; }
        public required Brush TypeBackground { get; init; }
        public required Brush TypeForeground { get; init; }
        public required string Endpoint { get; init; }
        public required string Group { get; init; }
        public required string DelayText { get; init; }
        public required Brush DelayBrush { get; init; }
        public required Brush DelayBackground { get; init; }
        public required Brush DelayBorder { get; init; }
        public required Visibility CurrentVisibility { get; init; }
        public required FontWeight NameWeight { get; init; }
    }

    #region Header actions

    private StackPanel BuildActions()
    {
        var add = new WpfButton { Style = (Style)FindResource("AccentButton"), Content = TrExtension.Tr("Add node"), Tag = UiKit.GlyphAdd };
        add.Click += (_, _) =>
        {
            var menu = new WpfContextMenu { PlacementTarget = add, Placement = System.Windows.Controls.Primitives.PlacementMode.Bottom };
            foreach (var type in _bridge.ServerTypes)
            {
                var item = new WpfMenuItem { Header = type.FullName, Tag = UiKit.GlyphAdd };
                item.Click += (_, _) => _bridge.AddServer(type);
                menu.Items.Add(item);
            }

            menu.IsOpen = true;
        };

        var paste = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Import from clipboard"), Tag = UiKit.GlyphPaste };
        paste.Click += (_, _) =>
        {
            _bridge.ImportServersFromClipboard();
            ShellView.Current?.ShowToast(TrExtension.Tr("Import from clipboard"));
        };

        var subs = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Subscriptions"), Tag = UiKit.GlyphSync };
        subs.Click += (_, _) =>
        {
            var manage = new WpfMenuItem { Header = TrExtension.Tr("Manage Subscriptions"), Tag = UiKit.GlyphSettings };
            manage.Click += (_, _) => _bridge.ManageSubscriptions();
            var direct = new WpfMenuItem { Header = TrExtension.Tr("Update Servers (No Proxy)"), Tag = UiKit.GlyphSync };
            direct.Click += (_, _) => _bridge.UpdateSubscriptions(false);
            var proxied = new WpfMenuItem { Header = TrExtension.Tr("Update Servers (Use Proxy)"), Tag = UiKit.GlyphShield };
            proxied.Click += (_, _) => _bridge.UpdateSubscriptions(true);
            new WpfContextMenu
            {
                PlacementTarget = subs,
                Placement = System.Windows.Controls.Primitives.PlacementMode.Bottom,
                Items = { manage, new Separator(), direct, proxied },
                IsOpen = true
            };
        };

        var test = new WpfButton { Style = (Style)FindResource("SubtleButton"), Content = TrExtension.Tr("Test latency"), Tag = UiKit.GlyphSpeed };
        test.Click += (_, _) => TestAsync(Rows.SelectedItems.OfType<NodeRow>().Select(r => r.Server).ToList()).Forget();

        return new StackPanel { Orientation = WpfOrientation.Horizontal, Children = { paste, Gap(), subs, Gap(), test, Gap(), add } };
    }

    private static FrameworkElement Gap() => new Border { Width = 8 };

    private async Task TestAsync(IReadOnlyCollection<Server> servers)
    {
        await _bridge.TestServersAsync(servers.Count > 0 ? servers : null);
        ShellView.Current?.ShowToast(TrExtension.Tr("Latency test finished"));
    }

    #endregion

    public void RefreshTelemetry()
    {
        FillRows();
    }

    public void Refresh()
    {
        var servers = _bridge.Servers;
        var groups = new List<GroupRow> { new(AllGroups, TrExtension.Tr("All nodes"), servers.Count) };
        groups.AddRange(servers.GroupBy(s => s.Group).Select(g => new GroupRow(g.Key, g.Key, g.Count())));
        if (groups.All(g => g.Key != _group))
            _group = AllGroups;

        var groupKey = $"{Global.Settings.Language}|{_group}|" + string.Join("|", groups.Select(g => $"{g.Key}:{g.Count}"));
        if (groupKey != _groupKey)
        {
            _groupKey = groupKey;
            _updating = true;
            GroupTabs.Children.Clear();
            foreach (var g in groups)
            {
                var tab = new System.Windows.Controls.RadioButton
                {
                    Style = (Style)FindResource("Segment"),
                    GroupName = "node-groups",
                    Content = new StackPanel
                    {
                        Orientation = WpfOrientation.Horizontal,
                        Children =
                        {
                            new TextBlock { Text = g.Name },
                            new TextBlock { Text = g.Count.ToString(), Style = (Style)FindResource("Mono"), FontSize = 11, Margin = new Thickness(6, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center }
                        }
                    },
                    IsChecked = g.Key == _group
                };
                tab.Checked += (_, _) =>
                {
                    if (_updating)
                        return;

                    _group = g.Key;
                    UpdateSubBanner();
                    FillRows();
                };
                GroupTabs.Children.Add(tab);
            }
            _updating = false;
        }

        UpdateSubBanner();
        FillRows();
    }

    private void UpdateSubBanner()
    {
        var sub = _group == AllGroups ? null : Global.Settings.Subscription.FirstOrDefault(s => s.Remark == _group);
        if (sub == null)
        {
            SubBanner.Visibility = Visibility.Collapsed;
            return;
        }

        SubBanner.Visibility = Visibility.Visible;
        SubBannerTitle.Text = string.IsNullOrWhiteSpace(sub.Title) ? sub.Remark : $"{sub.Remark} ({sub.Title})";

        if (sub.Upload is { } u && sub.Download is { } d)
        {
            var used = u + d;
            SubBannerUsage.Text = sub.Total is { } tot
                ? $"{SubscriptionParser.FormatBytes(used)} / {SubscriptionParser.FormatBytes(tot)}"
                : $"{SubscriptionParser.FormatBytes(used)} / ∞";
            var ratio = sub.Total is > 0 ? Math.Clamp((double)used / sub.Total.Value, 0, 1) : 0.2;
            SubBannerBarHost.Visibility = Visibility.Visible;
            SubBannerBarFill.Width = 120 * ratio;
        }
        else
        {
            SubBannerUsage.Text = string.Empty;
            SubBannerBarHost.Visibility = Visibility.Collapsed;
        }

        SubBannerExpire.Text = sub.Expire is { } exp
            ? $"{TrExtension.Tr("Expire")}: {DateTimeOffset.FromUnixTimeSeconds(exp).LocalDateTime:yyyy-MM-dd}"
            : string.Empty;
    }

    private void FillRows()
    {
        var current = _bridge.CurrentServer;
        var idle = _bridge.State is State.Waiting or State.Stopped;
        var query = Search.Text.Trim();
        var keep = Rows.SelectedItems.OfType<NodeRow>().Select(r => r.Server).ToHashSet();

        IEnumerable<Server> filtered = _bridge.Servers
            .Where(s => _group == AllGroups || s.Group == _group)
            .Where(s =>
            {
                if (query.Length == 0)
                    return true;
                var region = UiKit.ExtractRegion(s.Remarks);
                return $"{s.Remarks} {s.Address} {s.ConfigType} {region}".Contains(query, StringComparison.OrdinalIgnoreCase);
            });

        if (SortDelay?.IsChecked == true)
            filtered = filtered.OrderBy(s => s.Delay is >= 0 and < 1000 ? s.Delay : int.MaxValue).ThenBy(s => s.Remarks);
        else if (SortName?.IsChecked == true)
            filtered = filtered.OrderBy(s => s.Remarks);

        var sortKey = SortDelay?.IsChecked == true ? "delay" : SortName?.IsChecked == true ? "name" : "default";
        var filteredList = filtered.ToList();
        var rowsKey = $"{Global.Settings.Language}|{_group}|{query}|{sortKey}|{idle}|{current?.Remarks}:{current?.Address}:{current?.Port}|" +
                      string.Join("|", filteredList.Select(s => $"{s.Remarks}:{s.Address}:{s.Port}:{s.Group}:{s.ConfigType}:{s.Delay}:{ReferenceEquals(s, current)}"));
        if (rowsKey == _rowsKey)
            return;

        _rowsKey = rowsKey;

        var rows = filteredList
            .Select(s =>
            {
                var name = string.IsNullOrWhiteSpace(s.Remarks) ? $"{s.Address}:{s.Port}" : s.Remarks;
                var shortType = ServerHelper.GetUtilByTypeName(s.ConfigType.ToString()).ShortName;
                var (tBg, tFg) = UiKit.ProtocolBrushes(shortType);
                var (dBg, dFg, dBd) = UiKit.DelayPillBrushes(s.Delay);
                return new NodeRow
                {
                    Server = s,
                    Region = UiKit.ExtractRegion(name),
                    Name = name,
                    Type = shortType,
                    TypeBackground = tBg,
                    TypeForeground = tFg,
                    Endpoint = $"{s.Address}:{s.Port}",
                    Group = s.Group,
                    DelayText = UiKit.DelayText(s.Delay),
                    DelayBrush = dFg,
                    DelayBackground = dBg,
                    DelayBorder = dBd,
                    CurrentVisibility = ReferenceEquals(s, current) ? Visibility.Visible : Visibility.Hidden,
                    NameWeight = ReferenceEquals(s, current) ? FontWeights.SemiBold : FontWeights.Normal
                };
            })
            .ToList();

        Rows.ItemsSource = rows;
        foreach (var row in rows.Where(r => keep.Contains(r.Server)))
            Rows.SelectedItems.Add(row);

        CountText.Text = $"{rows.Count} / {_bridge.Servers.Count}";
        Empty.Visibility = rows.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
        EmptyText.Text = _bridge.Servers.Count == 0 ? TrExtension.Tr("No nodes yet") : TrExtension.Tr("No node matches");
    }

    private WpfContextMenu RowMenu(Server server, bool idle)
    {
        WpfMenuItem Item(string text, string glyph, Action action, bool enabled = true)
        {
            var item = new WpfMenuItem { Header = TrExtension.Tr(text), Tag = glyph, IsEnabled = enabled };
            item.Click += (_, _) => action();
            return item;
        }

        IReadOnlyCollection<Server> Targets()
        {
            var selected = Rows.SelectedItems.OfType<NodeRow>().Select(r => r.Server).ToList();
            return selected.Contains(server) ? selected : new[] { server };
        }

        return new WpfContextMenu
        {
            Items =
            {
                Item("Use this node", UiKit.GlyphCheck, () =>
                {
                    _bridge.CurrentServer = server;
                    ShellView.Current?.ShowToast(string.Format(TrExtension.Tr("Using {0}"), server.Remarks));
                }, idle),
                Item("Edit", UiKit.GlyphEdit, () => _bridge.EditServer(server)),
                Item("Test latency", UiKit.GlyphSpeed, () => TestAsync(Targets()).Forget()),
                new Separator(),
                Item("Copy share link", UiKit.GlyphLink, () =>
                {
                    _bridge.CopyShareLink(server, false);
                    ShellView.Current?.ShowToast(TrExtension.Tr("Share link copied"));
                }),
                Item("Copy Netch link", UiKit.GlyphCopy, () =>
                {
                    _bridge.CopyShareLink(server, true);
                    ShellView.Current?.ShowToast(TrExtension.Tr("Netch link copied"));
                }),
                new Separator(),
                Item("Delete", UiKit.GlyphDelete, () => _bridge.DeleteServers(Targets()), idle)
            }
        };
    }

    private void Tabs_Wheel(object sender, MouseWheelEventArgs e)
    {
        if (sender is ScrollViewer viewer)
        {
            viewer.ScrollToHorizontalOffset(viewer.HorizontalOffset - e.Delta / 3.0);
            e.Handled = true;
        }
    }

    private void Sort_Changed(object sender, RoutedEventArgs e)
    {
        if (IsLoaded && !_updating)
            FillRows();
    }

    private void Search_Changed(object sender, TextChangedEventArgs e)
    {
        if (IsLoaded)
            FillRows();
    }

    private void ManageSubs_Click(object sender, RoutedEventArgs e)
    {
        _bridge.ManageSubscriptions();
    }

    private void Rows_DoubleClick(object sender, MouseButtonEventArgs e)
    {
        if (Rows.SelectedItem is NodeRow row && _bridge.State is State.Waiting or State.Stopped)
        {
            _bridge.CurrentServer = row.Server;
            ShellView.Current?.ShowToast(string.Format(TrExtension.Tr("Using {0}"), row.Name));
        }
    }

    private void Rows_KeyDown(object sender, WpfKeyEventArgs e)
    {
        if (e.Key == Key.Delete && _bridge.State is State.Waiting or State.Stopped)
            _bridge.DeleteServers(Rows.SelectedItems.OfType<NodeRow>().Select(r => r.Server).ToList());
        else if (e.Key == Key.Enter && Rows.SelectedItem is NodeRow row)
            _bridge.EditServer(row.Server);
    }

    private void RowUse_Click(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: NodeRow row })
        {
            if (_bridge.State is State.Waiting or State.Stopped)
            {
                _bridge.CurrentServer = row.Server;
                ShellView.Current?.ShowToast(string.Format(TrExtension.Tr("Using {0}"), row.Name));
            }
            else
            {
                ShellView.Current?.ShowToast(TrExtension.Tr("Please press Stop button first"), true);
            }
        }
    }

    private void RowPing_Click(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: NodeRow row })
            TestAsync(new[] { row.Server }).Forget();
    }

    private void Row_RightClick(object sender, MouseButtonEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: NodeRow row } element)
        {
            var idle = _bridge.State is State.Waiting or State.Stopped;
            var menu = RowMenu(row.Server, idle);
            menu.PlacementTarget = element;
            menu.Placement = System.Windows.Controls.Primitives.PlacementMode.MousePoint;
            menu.IsOpen = true;
            e.Handled = true;
        }
    }

    private void RowMenu_Click(object sender, RoutedEventArgs e)
    {
        if (sender is FrameworkElement { DataContext: NodeRow row } element)
        {
            var idle = _bridge.State is State.Waiting or State.Stopped;
            var menu = RowMenu(row.Server, idle);
            menu.PlacementTarget = element;
            menu.Placement = System.Windows.Controls.Primitives.PlacementMode.Bottom;
            menu.IsOpen = true;
        }
    }
}
