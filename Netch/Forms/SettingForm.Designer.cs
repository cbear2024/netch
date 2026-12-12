using System.ComponentModel;

namespace Netch.Forms
{
    partial class SettingForm
    {
        /// <summary>
        /// Required designer variable.
        /// </summary>
        private IContainer components = null;

        /// <summary>
        /// Clean up any resources being used.
        /// </summary>
        /// <param name="disposing">true if managed resources should be disposed; otherwise, false.</param>
        protected override void Dispose(bool disposing)
        {
            if (disposing && (components != null))
            {
                components.Dispose();
            }

            base.Dispose(disposing);
        }

        #region Windows Form Designer generated code

        /// <summary>
        /// Required method for Designer support - do not modify
        /// the contents of this method with the code editor.
        /// </summary>
        private void InitializeComponent()
        {
            components = new Container();
            GeneralGroupBox = new System.Windows.Forms.GroupBox();
            V2RayGroupBox = new System.Windows.Forms.GroupBox();
            AioDNSGroupBox = new System.Windows.Forms.GroupBox();
            OtherGroupBox = new System.Windows.Forms.GroupBox();
            NFGroupBox = new System.Windows.Forms.GroupBox();
            TabControl = new TabControl();
            GeneralTabPage = new TabPage();
            OutboundDNSTextBox = new TextBox();
            PortGroupBox = new GroupBox();
            Socks5PortLabel = new Label();
            Socks5PortTextBox = new TextBox();
            AllowDevicesCheckBox = new CheckBox();
            OutboundDNSLabel = new Label();
            ServerPingTypeLabel = new Label();
            ICMPingRadioBtn = new RadioButton();
            TCPingRadioBtn = new RadioButton();
            ProfileCountLabel = new Label();
            ProfileCountTextBox = new TextBox();
            DetectionTickLabel = new Label();
            DetectionTickTextBox = new TextBox();
            StartedPingLabel = new Label();
            StartedPingIntervalTextBox = new TextBox();
            STUNServerLabel = new Label();
            STUN_ServerComboBox = new ComboBox();
            LanguageLabel = new Label();
            LanguageComboBox = new ComboBox();
            NFTabPage = new TabPage();
            FilterTCPCheckBox = new CheckBox();
            FilterUDPCheckBox = new CheckBox();
            FilterICMPCheckBox = new CheckBox();
            DNSHijackLabel = new Label();
            ICMPDelayLabel = new Label();
            ICMPDelayTextBox = new TextBox();
            FilterDNSCheckBox = new CheckBox();
            DNSHijackHostTextBox = new TextBox();
            HandleProcDNSCheckBox = new CheckBox();
            DNSProxyCheckBox = new CheckBox();
            ChildProcessHandleCheckBox = new CheckBox();
            WinTUNTabPage = new TabPage();
            WinTUNGroupBox = new GroupBox();
            TUNTAPAddressLabel = new Label();
            TUNTAPAddressTextBox = new TextBox();
            TUNTAPNetmaskLabel = new Label();
            TUNTAPNetmaskTextBox = new TextBox();
            TUNTAPGatewayLabel = new Label();
            TUNTAPGatewayTextBox = new TextBox();
            EnableIPv6CheckBox = new CheckBox();
            TUNTAPIPv6AddressLabel = new Label();
            TUNTAPIPv6AddressTextBox = new TextBox();
            TUNTAPIPv6GatewayLabel = new Label();
            TUNTAPIPv6GatewayTextBox = new TextBox();
            TUNTAPIPv6PrefixLabel = new Label();
            TUNTAPIPv6PrefixTextBox = new TextBox();
            TUNTAPDNSLabel = new Label();
            TUNTAPDNSTextBox = new TextBox();
            UseCustomDNSCheckBox = new CheckBox();
            ProxyDNSCheckBox = new CheckBox();
            GlobalBypassIPsButton = new Button();
            v2rayTabPage = new TabPage();
            DefFingerprintComboBox = new ComboBox();
            DefFingerprintLabel = new Label();
            EnableFragmentBox = new CheckBox();
            TLSAllowInsecureCheckBox = new CheckBox();
            UseMuxCheckBox = new CheckBox();
            KCPGroupBox = new GroupBox();
            mtuLabel = new Label();
            mtuTextBox = new TextBox();
            ttiLabel = new Label();
            ttiTextBox = new TextBox();
            uplinkCapacityLabel = new Label();
            uplinkCapacityTextBox = new TextBox();
            downlinkCapacityLabel = new Label();
            downlinkCapacityTextBox = new TextBox();
            readBufferSizeLabel = new Label();
            readBufferSizeTextBox = new TextBox();
            writeBufferSizeLabel = new Label();
            writeBufferSizeTextBox = new TextBox();
            congestionCheckBox = new CheckBox();
            HysteriaTabPage = new TabPage();
            HysteriaBandwidthGroupBox = new GroupBox();
            HysteriaDownMbpsTextBox = new TextBox();
            HysteriaUpMbpsTextBox = new TextBox();
            OtherTabPage = new TabPage();
            ExitWhenClosedCheckBox = new CheckBox();
            StopWhenExitedCheckBox = new CheckBox();
            StartWhenOpenedCheckBox = new CheckBox();
            MinimizeWhenStartedCheckBox = new CheckBox();
            RunAtStartupCheckBox = new CheckBox();
            CheckUpdateWhenOpenedCheckBox = new CheckBox();
            NoSupportDialogCheckBox = new CheckBox();
            CheckBetaUpdateCheckBox = new CheckBox();
            UpdateServersWhenOpenedCheckBox = new CheckBox();
            AioDNSTabPage = new TabPage();
            ChinaDNSLabel = new Label();
            ChinaDNSTextBox = new TextBox();
            OtherDNSLabel = new Label();
            OtherDNSTextBox = new TextBox();
            ControlButton = new Button();
            errorProvider = new ErrorProvider(components);
            tableLayoutPanel1 = new TableLayoutPanel();
            TabControl.SuspendLayout();
            GeneralTabPage.SuspendLayout();
            PortGroupBox.SuspendLayout();
            NFTabPage.SuspendLayout();
            WinTUNTabPage.SuspendLayout();
            WinTUNGroupBox.SuspendLayout();
            v2rayTabPage.SuspendLayout();
            KCPGroupBox.SuspendLayout();
            HysteriaTabPage.SuspendLayout();
            HysteriaBandwidthGroupBox.SuspendLayout();
            OtherTabPage.SuspendLayout();
            AioDNSTabPage.SuspendLayout();
            ((ISupportInitialize)errorProvider).BeginInit();
            tableLayoutPanel1.SuspendLayout();
            SuspendLayout();
            // 
            // TabControl
            // 
            TabControl.Appearance = TabAppearance.FlatButtons;
            TabControl.Controls.Add(GeneralTabPage);
            TabControl.Controls.Add(NFTabPage);
            TabControl.Controls.Add(WinTUNTabPage);
            TabControl.Controls.Add(v2rayTabPage);
            TabControl.Controls.Add(HysteriaTabPage);
            TabControl.Controls.Add(OtherTabPage);
            TabControl.Controls.Add(AioDNSTabPage);
            TabControl.Dock = DockStyle.Top;
            TabControl.Location = new Point(3, 3);
            TabControl.Name = "TabControl";
            TabControl.SelectedIndex = 0;
            TabControl.Size = new System.Drawing.Size(558, 433);
            TabControl.TabIndex = 0;
            // 
            // GeneralTabPage
            // 
            GeneralTabPage.Controls.Add(GeneralGroupBox);
            GeneralGroupBox.Controls.Add(OutboundDNSTextBox);
            GeneralTabPage.Controls.Add(PortGroupBox);
            GeneralGroupBox.Controls.Add(OutboundDNSLabel);
            GeneralGroupBox.Controls.Add(ServerPingTypeLabel);
            GeneralGroupBox.Controls.Add(ICMPingRadioBtn);
            GeneralGroupBox.Controls.Add(TCPingRadioBtn);
            GeneralGroupBox.Controls.Add(ProfileCountLabel);
            GeneralGroupBox.Controls.Add(ProfileCountTextBox);
            GeneralGroupBox.Controls.Add(DetectionTickLabel);
            GeneralGroupBox.Controls.Add(DetectionTickTextBox);
            GeneralGroupBox.Controls.Add(StartedPingLabel);
            GeneralGroupBox.Controls.Add(StartedPingIntervalTextBox);
            GeneralGroupBox.Controls.Add(STUNServerLabel);
            GeneralGroupBox.Controls.Add(STUN_ServerComboBox);
            GeneralGroupBox.Controls.Add(LanguageLabel);
            GeneralGroupBox.Controls.Add(LanguageComboBox);
            GeneralTabPage.Location = new Point(4, 29);
            GeneralTabPage.Name = "GeneralTabPage";
            GeneralTabPage.Padding = new System.Windows.Forms.Padding(0);
            GeneralTabPage.Size = new System.Drawing.Size(550, 400);
            GeneralTabPage.TabIndex = 0;
            GeneralTabPage.Text = "General";
            // 
            // OutboundDNSTextBox
            // 
            OutboundDNSTextBox.Location = new System.Drawing.Point(200, 44);
            OutboundDNSTextBox.Name = "OutboundDNSTextBox";
            OutboundDNSTextBox.Size = new System.Drawing.Size(280, 23);
            OutboundDNSTextBox.TabIndex = 15;
            // 
            // PortGroupBox
            // 
            PortGroupBox.Controls.Add(Socks5PortLabel);
            PortGroupBox.Controls.Add(Socks5PortTextBox);
            PortGroupBox.Controls.Add(AllowDevicesCheckBox);
            PortGroupBox.Location = new System.Drawing.Point(0, 16);
            PortGroupBox.Name = "PortGroupBox";
            PortGroupBox.Size = new System.Drawing.Size(550, 100);
            PortGroupBox.TabIndex = 0;
            PortGroupBox.TabStop = false;
            PortGroupBox.Text = "Local Port";
            // 
            // Socks5PortLabel
            // 
            Socks5PortLabel.AutoSize = true;
            Socks5PortLabel.Location = new System.Drawing.Point(16, 36);
            Socks5PortLabel.Name = "Socks5PortLabel";
            Socks5PortLabel.Size = new Size(44, 17);
            Socks5PortLabel.TabIndex = 0;
            Socks5PortLabel.Text = "Mixed";
            // 
            // Socks5PortTextBox
            // 
            Socks5PortTextBox.Location = new System.Drawing.Point(200, 32);
            Socks5PortTextBox.Name = "Socks5PortTextBox";
            Socks5PortTextBox.Size = new System.Drawing.Size(96, 23);
            Socks5PortTextBox.TabIndex = 1;
            Socks5PortTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // AllowDevicesCheckBox
            // 
            AllowDevicesCheckBox.AutoSize = true;
            AllowDevicesCheckBox.Location = new System.Drawing.Point(16, 66);
            AllowDevicesCheckBox.Name = "AllowDevicesCheckBox";
            AllowDevicesCheckBox.Size = new Size(206, 21);
            AllowDevicesCheckBox.TabIndex = 4;
            AllowDevicesCheckBox.Text = "Allow other Devices to connect";
            AllowDevicesCheckBox.TextAlign = ContentAlignment.MiddleRight;
            AllowDevicesCheckBox.UseVisualStyleBackColor = true;
            // 
            // OutboundDNSLabel
            // 
            OutboundDNSLabel.AutoSize = true;
            OutboundDNSLabel.Location = new System.Drawing.Point(16, 48);
            OutboundDNSLabel.Name = "OutboundDNSLabel";
            OutboundDNSLabel.Size = new Size(97, 17);
            OutboundDNSLabel.TabIndex = 2;
            OutboundDNSLabel.Text = "Outbound DNS";
            // 
            // ServerPingTypeLabel
            // 
            ServerPingTypeLabel.AutoSize = true;
            ServerPingTypeLabel.Location = new System.Drawing.Point(16, 16);
            ServerPingTypeLabel.Name = "ServerPingTypeLabel";
            ServerPingTypeLabel.Size = new Size(86, 17);
            ServerPingTypeLabel.TabIndex = 2;
            ServerPingTypeLabel.Text = "Ping Protocol";
            // 
            // ICMPingRadioBtn
            // 
            ICMPingRadioBtn.AutoSize = true;
            ICMPingRadioBtn.Location = new System.Drawing.Point(200, 14);
            ICMPingRadioBtn.Name = "ICMPingRadioBtn";
            ICMPingRadioBtn.Size = new Size(75, 21);
            ICMPingRadioBtn.TabIndex = 3;
            ICMPingRadioBtn.TabStop = true;
            ICMPingRadioBtn.Text = "ICMPing";
            ICMPingRadioBtn.UseVisualStyleBackColor = true;
            // 
            // TCPingRadioBtn
            // 
            TCPingRadioBtn.AutoSize = true;
            TCPingRadioBtn.Location = new System.Drawing.Point(320, 14);
            TCPingRadioBtn.Name = "TCPingRadioBtn";
            TCPingRadioBtn.Size = new Size(66, 21);
            TCPingRadioBtn.TabIndex = 4;
            TCPingRadioBtn.TabStop = true;
            TCPingRadioBtn.Text = "TCPing";
            TCPingRadioBtn.UseVisualStyleBackColor = true;
            // 
            // ProfileCountLabel
            // 
            ProfileCountLabel.AutoSize = true;
            ProfileCountLabel.Location = new System.Drawing.Point(16, 80);
            ProfileCountLabel.Name = "ProfileCountLabel";
            ProfileCountLabel.Size = new Size(83, 17);
            ProfileCountLabel.TabIndex = 5;
            ProfileCountLabel.Text = "Profile Count";
            // 
            // ProfileCountTextBox
            // 
            ProfileCountTextBox.Location = new System.Drawing.Point(200, 76);
            ProfileCountTextBox.Name = "ProfileCountTextBox";
            ProfileCountTextBox.Size = new System.Drawing.Size(96, 23);
            ProfileCountTextBox.TabIndex = 6;
            ProfileCountTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // DetectionTickLabel
            // 
            DetectionTickLabel.AutoSize = true;
            DetectionTickLabel.Location = new System.Drawing.Point(16, 112);
            DetectionTickLabel.Name = "DetectionTickLabel";
            DetectionTickLabel.Size = new Size(117, 17);
            DetectionTickLabel.TabIndex = 7;
            DetectionTickLabel.Text = "Detection Tick(sec)";
            // 
            // DetectionTickTextBox
            // 
            DetectionTickTextBox.Location = new System.Drawing.Point(200, 108);
            DetectionTickTextBox.Name = "DetectionTickTextBox";
            DetectionTickTextBox.Size = new System.Drawing.Size(96, 23);
            DetectionTickTextBox.TabIndex = 8;
            DetectionTickTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // StartedPingLabel
            // 
            StartedPingLabel.AutoSize = true;
            StartedPingLabel.Location = new System.Drawing.Point(16, 144);
            StartedPingLabel.Name = "StartedPingLabel";
            StartedPingLabel.Size = new Size(153, 17);
            StartedPingLabel.TabIndex = 9;
            StartedPingLabel.Text = "Delay test after start(sec)";
            // 
            // StartedPingIntervalTextBox
            // 
            StartedPingIntervalTextBox.Location = new System.Drawing.Point(200, 140);
            StartedPingIntervalTextBox.Name = "StartedPingIntervalTextBox";
            StartedPingIntervalTextBox.Size = new System.Drawing.Size(96, 23);
            StartedPingIntervalTextBox.TabIndex = 10;
            StartedPingIntervalTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // STUNServerLabel
            // 
            STUNServerLabel.AutoSize = true;
            STUNServerLabel.Location = new System.Drawing.Point(16, 176);
            STUNServerLabel.Name = "STUNServerLabel";
            STUNServerLabel.Size = new Size(82, 17);
            STUNServerLabel.TabIndex = 11;
            STUNServerLabel.Text = "STUN Server";
            // 
            // STUN_ServerComboBox
            // 
            STUN_ServerComboBox.AutoCompleteMode = AutoCompleteMode.Suggest;
            STUN_ServerComboBox.Location = new System.Drawing.Point(200, 171);
            STUN_ServerComboBox.Name = "STUN_ServerComboBox";
            STUN_ServerComboBox.Size = new System.Drawing.Size(280, 25);
            STUN_ServerComboBox.TabIndex = 12;
            // 
            // LanguageLabel
            // 
            LanguageLabel.AutoSize = true;
            LanguageLabel.Location = new System.Drawing.Point(16, 208);
            LanguageLabel.Name = "LanguageLabel";
            LanguageLabel.Size = new Size(65, 17);
            LanguageLabel.TabIndex = 13;
            LanguageLabel.Text = "Language";
            // 
            // LanguageComboBox
            // 
            LanguageComboBox.DropDownStyle = ComboBoxStyle.DropDownList;
            LanguageComboBox.FormattingEnabled = true;
            LanguageComboBox.Location = new System.Drawing.Point(200, 203);
            LanguageComboBox.Name = "LanguageComboBox";
            LanguageComboBox.Size = new System.Drawing.Size(160, 25);
            LanguageComboBox.TabIndex = 14;
            // 
            // NFTabPage
            // 
            NFTabPage.Controls.Add(NFGroupBox);
            NFGroupBox.Controls.Add(FilterTCPCheckBox);
            NFGroupBox.Controls.Add(FilterUDPCheckBox);
            NFGroupBox.Controls.Add(FilterICMPCheckBox);
            NFGroupBox.Controls.Add(DNSHijackLabel);
            NFGroupBox.Controls.Add(ICMPDelayLabel);
            NFGroupBox.Controls.Add(ICMPDelayTextBox);
            NFGroupBox.Controls.Add(FilterDNSCheckBox);
            NFGroupBox.Controls.Add(DNSHijackHostTextBox);
            NFGroupBox.Controls.Add(HandleProcDNSCheckBox);
            NFGroupBox.Controls.Add(DNSProxyCheckBox);
            NFGroupBox.Controls.Add(ChildProcessHandleCheckBox);
            NFTabPage.Location = new Point(4, 29);
            NFTabPage.Name = "NFTabPage";
            NFTabPage.Padding = new System.Windows.Forms.Padding(0);
            NFTabPage.Size = new System.Drawing.Size(550, 400);
            NFTabPage.TabIndex = 1;
            NFTabPage.Text = "Process Mode";
            // 
            // FilterTCPCheckBox
            // 
            FilterTCPCheckBox.AutoSize = true;
            FilterTCPCheckBox.Location = new System.Drawing.Point(16, 14);
            FilterTCPCheckBox.Name = "FilterTCPCheckBox";
            FilterTCPCheckBox.Size = new Size(94, 21);
            FilterTCPCheckBox.TabIndex = 1;
            FilterTCPCheckBox.Text = "Handle TCP";
            FilterTCPCheckBox.UseVisualStyleBackColor = true;
            // 
            // FilterUDPCheckBox
            // 
            FilterUDPCheckBox.AutoSize = true;
            FilterUDPCheckBox.Location = new System.Drawing.Point(266, 14);
            FilterUDPCheckBox.Name = "FilterUDPCheckBox";
            FilterUDPCheckBox.Size = new Size(97, 21);
            FilterUDPCheckBox.TabIndex = 2;
            FilterUDPCheckBox.Text = "Handle UDP";
            FilterUDPCheckBox.UseVisualStyleBackColor = true;
            // 
            // FilterICMPCheckBox
            // 
            FilterICMPCheckBox.AutoSize = true;
            FilterICMPCheckBox.Location = new System.Drawing.Point(16, 46);
            FilterICMPCheckBox.Name = "FilterICMPCheckBox";
            FilterICMPCheckBox.Size = new Size(103, 21);
            FilterICMPCheckBox.TabIndex = 3;
            FilterICMPCheckBox.Text = "Handle ICMP";
            FilterICMPCheckBox.UseVisualStyleBackColor = true;
            // 
            // DNSHijackLabel
            // 
            DNSHijackLabel.AutoSize = true;
            DNSHijackLabel.Location = new System.Drawing.Point(16, 144);
            DNSHijackLabel.Name = "DNSHijackLabel";
            DNSHijackLabel.Size = new Size(34, 17);
            DNSHijackLabel.TabIndex = 3;
            DNSHijackLabel.Text = "DNS";
            // 
            // ICMPDelayLabel
            // 
            ICMPDelayLabel.AutoSize = true;
            ICMPDelayLabel.Location = new System.Drawing.Point(16, 80);
            ICMPDelayLabel.Name = "ICMPDelayLabel";
            ICMPDelayLabel.Size = new Size(99, 17);
            ICMPDelayLabel.TabIndex = 3;
            ICMPDelayLabel.Text = "ICMP delay(ms)";
            // 
            // ICMPDelayTextBox
            // 
            ICMPDelayTextBox.DataBindings.Add(new Binding("Enabled", FilterICMPCheckBox, "Checked", true));
            ICMPDelayTextBox.Location = new System.Drawing.Point(200, 76);
            ICMPDelayTextBox.Name = "ICMPDelayTextBox";
            ICMPDelayTextBox.Size = new System.Drawing.Size(96, 23);
            ICMPDelayTextBox.TabIndex = 4;
            ICMPDelayTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // FilterDNSCheckBox
            // 
            FilterDNSCheckBox.AutoSize = true;
            FilterDNSCheckBox.Location = new System.Drawing.Point(16, 110);
            FilterDNSCheckBox.Name = "FilterDNSCheckBox";
            FilterDNSCheckBox.Size = new Size(191, 21);
            FilterDNSCheckBox.TabIndex = 5;
            FilterDNSCheckBox.Text = "Handle DNS (DNS hijacking)";
            FilterDNSCheckBox.UseVisualStyleBackColor = true;
            // 
            // DNSHijackHostTextBox
            // 
            DNSHijackHostTextBox.DataBindings.Add(new Binding("Enabled", FilterDNSCheckBox, "Checked", true));
            DNSHijackHostTextBox.Location = new System.Drawing.Point(200, 140);
            DNSHijackHostTextBox.Name = "DNSHijackHostTextBox";
            DNSHijackHostTextBox.Size = new System.Drawing.Size(280, 23);
            DNSHijackHostTextBox.TabIndex = 6;
            DNSHijackHostTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // HandleProcDNSCheckBox
            // 
            HandleProcDNSCheckBox.AutoSize = true;
            HandleProcDNSCheckBox.DataBindings.Add(new Binding("Enabled", FilterDNSCheckBox, "Checked", true));
            HandleProcDNSCheckBox.Location = new System.Drawing.Point(16, 174);
            HandleProcDNSCheckBox.Name = "HandleProcDNSCheckBox";
            HandleProcDNSCheckBox.Size = new Size(208, 21);
            HandleProcDNSCheckBox.TabIndex = 7;
            HandleProcDNSCheckBox.Text = "Handle handled process's DNS";
            HandleProcDNSCheckBox.UseVisualStyleBackColor = true;
            // 
            // DNSProxyCheckBox
            // 
            DNSProxyCheckBox.AutoSize = true;
            DNSProxyCheckBox.DataBindings.Add(new Binding("Enabled", FilterDNSCheckBox, "Checked", true));
            DNSProxyCheckBox.Location = new System.Drawing.Point(16, 206);
            DNSProxyCheckBox.Name = "DNSProxyCheckBox";
            DNSProxyCheckBox.Size = new Size(185, 21);
            DNSProxyCheckBox.TabIndex = 8;
            DNSProxyCheckBox.Text = "Handle DNS through proxy";
            DNSProxyCheckBox.UseVisualStyleBackColor = true;
            // 
            // ChildProcessHandleCheckBox
            // 
            ChildProcessHandleCheckBox.AutoSize = true;
            ChildProcessHandleCheckBox.Location = new System.Drawing.Point(16, 238);
            ChildProcessHandleCheckBox.Name = "ChildProcessHandleCheckBox";
            ChildProcessHandleCheckBox.Size = new Size(149, 21);
            ChildProcessHandleCheckBox.TabIndex = 9;
            ChildProcessHandleCheckBox.Text = "Handle child process";
            ChildProcessHandleCheckBox.UseVisualStyleBackColor = true;
            // 
            // WinTUNTabPage
            // 
            WinTUNTabPage.Controls.Add(WinTUNGroupBox);
            WinTUNTabPage.Controls.Add(GlobalBypassIPsButton);
            WinTUNTabPage.Location = new Point(4, 29);
            WinTUNTabPage.Name = "WinTUNTabPage";
            WinTUNTabPage.Padding = new System.Windows.Forms.Padding(0);
            WinTUNTabPage.Size = new System.Drawing.Size(550, 400);
            WinTUNTabPage.TabIndex = 2;
            WinTUNTabPage.Text = "WinTUN";
            // 
            // WinTUNGroupBox
            // 
            WinTUNGroupBox.Controls.Add(TUNTAPAddressLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPAddressTextBox);
            WinTUNGroupBox.Controls.Add(TUNTAPNetmaskLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPNetmaskTextBox);
            WinTUNGroupBox.Controls.Add(TUNTAPGatewayLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPGatewayTextBox);
            WinTUNGroupBox.Controls.Add(EnableIPv6CheckBox);
            WinTUNGroupBox.Controls.Add(TUNTAPIPv6AddressLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPIPv6AddressTextBox);
            WinTUNGroupBox.Controls.Add(TUNTAPIPv6GatewayLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPIPv6GatewayTextBox);
            WinTUNGroupBox.Controls.Add(TUNTAPIPv6PrefixLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPIPv6PrefixTextBox);
            WinTUNGroupBox.Controls.Add(TUNTAPDNSLabel);
            WinTUNGroupBox.Controls.Add(TUNTAPDNSTextBox);
            WinTUNGroupBox.Controls.Add(UseCustomDNSCheckBox);
            WinTUNGroupBox.Controls.Add(ProxyDNSCheckBox);
            WinTUNGroupBox.Location = new System.Drawing.Point(0, 16);
            WinTUNGroupBox.Name = "WinTUNGroupBox";
            WinTUNGroupBox.Size = new System.Drawing.Size(550, 304);
            WinTUNGroupBox.TabIndex = 0;
            WinTUNGroupBox.TabStop = false;
            // 
            // TUNTAPAddressLabel
            // 
            TUNTAPAddressLabel.AutoSize = true;
            TUNTAPAddressLabel.Location = new System.Drawing.Point(16, 16);
            TUNTAPAddressLabel.Name = "TUNTAPAddressLabel";
            TUNTAPAddressLabel.Size = new Size(56, 17);
            TUNTAPAddressLabel.TabIndex = 0;
            TUNTAPAddressLabel.Text = "Address";
            // 
            // TUNTAPAddressTextBox
            // 
            TUNTAPAddressTextBox.Location = new System.Drawing.Point(200, 12);
            TUNTAPAddressTextBox.Name = "TUNTAPAddressTextBox";
            TUNTAPAddressTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPAddressTextBox.TabIndex = 1;
            TUNTAPAddressTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // TUNTAPNetmaskLabel
            // 
            TUNTAPNetmaskLabel.AutoSize = true;
            TUNTAPNetmaskLabel.Location = new System.Drawing.Point(16, 48);
            TUNTAPNetmaskLabel.Name = "TUNTAPNetmaskLabel";
            TUNTAPNetmaskLabel.Size = new Size(60, 17);
            TUNTAPNetmaskLabel.TabIndex = 2;
            TUNTAPNetmaskLabel.Text = "Netmask";
            // 
            // TUNTAPNetmaskTextBox
            // 
            TUNTAPNetmaskTextBox.Location = new System.Drawing.Point(200, 44);
            TUNTAPNetmaskTextBox.Name = "TUNTAPNetmaskTextBox";
            TUNTAPNetmaskTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPNetmaskTextBox.TabIndex = 3;
            TUNTAPNetmaskTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // TUNTAPGatewayLabel
            // 
            TUNTAPGatewayLabel.AutoSize = true;
            TUNTAPGatewayLabel.Location = new System.Drawing.Point(16, 80);
            TUNTAPGatewayLabel.Name = "TUNTAPGatewayLabel";
            TUNTAPGatewayLabel.Size = new Size(57, 17);
            TUNTAPGatewayLabel.TabIndex = 4;
            TUNTAPGatewayLabel.Text = "Gateway";
            // 
            // TUNTAPGatewayTextBox
            // 
            TUNTAPGatewayTextBox.Location = new System.Drawing.Point(200, 76);
            TUNTAPGatewayTextBox.Name = "TUNTAPGatewayTextBox";
            TUNTAPGatewayTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPGatewayTextBox.TabIndex = 5;
            TUNTAPGatewayTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // TUNTAPDNSLabel
            // 
            TUNTAPDNSLabel.AutoSize = true;
            EnableIPv6CheckBox.AutoSize = true;
            EnableIPv6CheckBox.Location = new System.Drawing.Point(16, 110);
            EnableIPv6CheckBox.Name = "EnableIPv6CheckBox";
            EnableIPv6CheckBox.Size = new Size(103, 21);
            EnableIPv6CheckBox.TabIndex = 6;
            EnableIPv6CheckBox.Text = "Enable IPv6";
            EnableIPv6CheckBox.UseVisualStyleBackColor = true;
            // 
            // TUNTAPIPv6AddressLabel
            // 
            TUNTAPIPv6AddressLabel.AutoSize = true;
            TUNTAPIPv6AddressLabel.Location = new System.Drawing.Point(16, 144);
            TUNTAPIPv6AddressLabel.Name = "TUNTAPIPv6AddressLabel";
            TUNTAPIPv6AddressLabel.Size = new Size(80, 17);
            TUNTAPIPv6AddressLabel.TabIndex = 7;
            TUNTAPIPv6AddressLabel.Text = "IPv6 Address";
            // 
            // TUNTAPIPv6AddressTextBox
            // 
            TUNTAPIPv6AddressTextBox.Location = new System.Drawing.Point(200, 140);
            TUNTAPIPv6AddressTextBox.Name = "TUNTAPIPv6AddressTextBox";
            TUNTAPIPv6AddressTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPIPv6AddressTextBox.TabIndex = 8;
            TUNTAPIPv6AddressTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // TUNTAPIPv6GatewayLabel
            // 
            TUNTAPIPv6GatewayLabel.AutoSize = true;
            TUNTAPIPv6GatewayLabel.Location = new System.Drawing.Point(16, 176);
            TUNTAPIPv6GatewayLabel.Name = "TUNTAPIPv6GatewayLabel";
            TUNTAPIPv6GatewayLabel.Size = new Size(81, 17);
            TUNTAPIPv6GatewayLabel.TabIndex = 9;
            TUNTAPIPv6GatewayLabel.Text = "IPv6 Gateway";
            // 
            // TUNTAPIPv6GatewayTextBox
            // 
            TUNTAPIPv6GatewayTextBox.Location = new System.Drawing.Point(200, 172);
            TUNTAPIPv6GatewayTextBox.Name = "TUNTAPIPv6GatewayTextBox";
            TUNTAPIPv6GatewayTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPIPv6GatewayTextBox.TabIndex = 10;
            TUNTAPIPv6GatewayTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // TUNTAPIPv6PrefixLabel
            // 
            TUNTAPIPv6PrefixLabel.AutoSize = true;
            TUNTAPIPv6PrefixLabel.Location = new System.Drawing.Point(16, 208);
            TUNTAPIPv6PrefixLabel.Name = "TUNTAPIPv6PrefixLabel";
            TUNTAPIPv6PrefixLabel.Size = new Size(84, 17);
            TUNTAPIPv6PrefixLabel.TabIndex = 11;
            TUNTAPIPv6PrefixLabel.Text = "IPv6 Prefix";
            // 
            // TUNTAPIPv6PrefixTextBox
            // 
            TUNTAPIPv6PrefixTextBox.Location = new System.Drawing.Point(200, 204);
            TUNTAPIPv6PrefixTextBox.Name = "TUNTAPIPv6PrefixTextBox";
            TUNTAPIPv6PrefixTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPIPv6PrefixTextBox.TabIndex = 12;
            TUNTAPIPv6PrefixTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // TUNTAPDNSLabel
            // 
            TUNTAPDNSLabel.Location = new System.Drawing.Point(16, 240);
            TUNTAPDNSLabel.Name = "TUNTAPDNSLabel";
            TUNTAPDNSLabel.Size = new Size(34, 17);
            TUNTAPDNSLabel.TabIndex = 6;
            TUNTAPDNSLabel.Text = "DNS";
            // 
            // TUNTAPDNSTextBox
            // 
            TUNTAPDNSTextBox.DataBindings.Add(new Binding("Enabled", UseCustomDNSCheckBox, "Checked", true));
            TUNTAPDNSTextBox.Location = new System.Drawing.Point(200, 236);
            TUNTAPDNSTextBox.Name = "TUNTAPDNSTextBox";
            TUNTAPDNSTextBox.Size = new System.Drawing.Size(280, 23);
            TUNTAPDNSTextBox.TabIndex = 7;
            TUNTAPDNSTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // UseCustomDNSCheckBox
            // 
            UseCustomDNSCheckBox.AutoSize = true;
            UseCustomDNSCheckBox.Location = new System.Drawing.Point(16, 270);
            UseCustomDNSCheckBox.Name = "UseCustomDNSCheckBox";
            UseCustomDNSCheckBox.Size = new Size(125, 21);
            UseCustomDNSCheckBox.TabIndex = 8;
            UseCustomDNSCheckBox.Text = "Use custom DNS";
            UseCustomDNSCheckBox.UseVisualStyleBackColor = true;
            UseCustomDNSCheckBox.Click += TUNTAPUseCustomDNSCheckBox_CheckedChanged;
            // 
            // ProxyDNSCheckBox
            // 
            ProxyDNSCheckBox.AutoSize = true;
            ProxyDNSCheckBox.DataBindings.Add(new Binding("Visible", UseCustomDNSCheckBox, "Checked", true));
            ProxyDNSCheckBox.Location = new System.Drawing.Point(266, 270);
            ProxyDNSCheckBox.Name = "ProxyDNSCheckBox";
            ProxyDNSCheckBox.Size = new Size(89, 21);
            ProxyDNSCheckBox.TabIndex = 9;
            ProxyDNSCheckBox.Text = "Proxy DNS";
            ProxyDNSCheckBox.UseVisualStyleBackColor = true;
            // 
            // GlobalBypassIPsButton
            // 
            GlobalBypassIPsButton.Location = new System.Drawing.Point(0, 328);
            GlobalBypassIPsButton.Name = "GlobalBypassIPsButton";
            GlobalBypassIPsButton.Size = new System.Drawing.Size(160, 32);
            GlobalBypassIPsButton.TabIndex = 1;
            GlobalBypassIPsButton.Text = "Global Bypass IPs";
            GlobalBypassIPsButton.UseVisualStyleBackColor = true;
            GlobalBypassIPsButton.Click += GlobalBypassIPsButton_Click;
            // 
            // v2rayTabPage
            // 
            v2rayTabPage.Controls.Add(V2RayGroupBox);
            V2RayGroupBox.Controls.Add(DefFingerprintComboBox);
            V2RayGroupBox.Controls.Add(DefFingerprintLabel);
            V2RayGroupBox.Controls.Add(EnableFragmentBox);
            V2RayGroupBox.Controls.Add(TLSAllowInsecureCheckBox);
            V2RayGroupBox.Controls.Add(UseMuxCheckBox);
            v2rayTabPage.Controls.Add(KCPGroupBox);
            v2rayTabPage.Location = new Point(4, 29);
            v2rayTabPage.Name = "v2rayTabPage";
            v2rayTabPage.Padding = new System.Windows.Forms.Padding(0);
            v2rayTabPage.Size = new System.Drawing.Size(550, 400);
            v2rayTabPage.TabIndex = 3;
            v2rayTabPage.Text = "V2Ray";
            // 
            // DefFingerprintComboBox
            // 
            DefFingerprintComboBox.DropDownStyle = ComboBoxStyle.DropDownList;
            DefFingerprintComboBox.FormattingEnabled = true;
            DefFingerprintComboBox.Location = new System.Drawing.Point(200, 75);
            DefFingerprintComboBox.Name = "DefFingerprintComboBox";
            DefFingerprintComboBox.Size = new System.Drawing.Size(160, 25);
            DefFingerprintComboBox.TabIndex = 15;
            // 
            // DefFingerprintLabel
            // 
            DefFingerprintLabel.AutoSize = true;
            DefFingerprintLabel.Location = new System.Drawing.Point(16, 80);
            DefFingerprintLabel.Name = "DefFingerprintLabel";
            DefFingerprintLabel.Size = new Size(116, 17);
            DefFingerprintLabel.TabIndex = 0;
            DefFingerprintLabel.Text = "Default Fingerprint";
            // 
            // EnableFragmentBox
            // 
            EnableFragmentBox.AutoSize = true;
            EnableFragmentBox.Location = new System.Drawing.Point(16, 14);
            EnableFragmentBox.Name = "EnableFragmentBox";
            EnableFragmentBox.Size = new Size(125, 21);
            EnableFragmentBox.TabIndex = 0;
            EnableFragmentBox.Text = "Enable Fragment";
            EnableFragmentBox.UseVisualStyleBackColor = true;
            // 
            // TLSAllowInsecureCheckBox
            // 
            TLSAllowInsecureCheckBox.AutoSize = true;
            TLSAllowInsecureCheckBox.Location = new System.Drawing.Point(266, 14);
            TLSAllowInsecureCheckBox.Name = "TLSAllowInsecureCheckBox";
            TLSAllowInsecureCheckBox.Size = new Size(131, 21);
            TLSAllowInsecureCheckBox.TabIndex = 1;
            TLSAllowInsecureCheckBox.Text = "TLS AllowInsecure";
            TLSAllowInsecureCheckBox.UseVisualStyleBackColor = true;
            // 
            // UseMuxCheckBox
            // 
            UseMuxCheckBox.AutoSize = true;
            UseMuxCheckBox.Location = new System.Drawing.Point(16, 46);
            UseMuxCheckBox.Name = "UseMuxCheckBox";
            UseMuxCheckBox.Size = new Size(78, 21);
            UseMuxCheckBox.TabIndex = 2;
            UseMuxCheckBox.Text = "Use Mux";
            UseMuxCheckBox.UseVisualStyleBackColor = true;
            // 
            // KCPGroupBox
            // 
            KCPGroupBox.Controls.Add(mtuLabel);
            KCPGroupBox.Controls.Add(mtuTextBox);
            KCPGroupBox.Controls.Add(ttiLabel);
            KCPGroupBox.Controls.Add(ttiTextBox);
            KCPGroupBox.Controls.Add(uplinkCapacityLabel);
            KCPGroupBox.Controls.Add(uplinkCapacityTextBox);
            KCPGroupBox.Controls.Add(downlinkCapacityLabel);
            KCPGroupBox.Controls.Add(downlinkCapacityTextBox);
            KCPGroupBox.Controls.Add(readBufferSizeLabel);
            KCPGroupBox.Controls.Add(readBufferSizeTextBox);
            KCPGroupBox.Controls.Add(writeBufferSizeLabel);
            KCPGroupBox.Controls.Add(writeBufferSizeTextBox);
            KCPGroupBox.Controls.Add(congestionCheckBox);
            KCPGroupBox.Location = new System.Drawing.Point(0, 136);
            KCPGroupBox.Name = "KCPGroupBox";
            KCPGroupBox.Size = new System.Drawing.Size(550, 260);
            KCPGroupBox.TabIndex = 3;
            KCPGroupBox.TabStop = false;
            KCPGroupBox.Text = "KCP";
            // 
            // mtuLabel
            // 
            mtuLabel.AutoSize = true;
            mtuLabel.Location = new System.Drawing.Point(16, 36);
            mtuLabel.Name = "mtuLabel";
            mtuLabel.Size = new Size(36, 17);
            mtuLabel.TabIndex = 0;
            mtuLabel.Text = "MTU";
            // 
            // mtuTextBox
            // 
            mtuTextBox.Location = new System.Drawing.Point(200, 32);
            mtuTextBox.Name = "mtuTextBox";
            mtuTextBox.Size = new System.Drawing.Size(96, 23);
            mtuTextBox.TabIndex = 1;
            mtuTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // ttiLabel
            // 
            ttiLabel.AutoSize = true;
            ttiLabel.Location = new System.Drawing.Point(16, 68);
            ttiLabel.Name = "ttiLabel";
            ttiLabel.Size = new Size(26, 17);
            ttiLabel.TabIndex = 2;
            ttiLabel.Text = "TTI";
            // 
            // ttiTextBox
            // 
            ttiTextBox.Location = new System.Drawing.Point(200, 64);
            ttiTextBox.Name = "ttiTextBox";
            ttiTextBox.Size = new System.Drawing.Size(96, 23);
            ttiTextBox.TabIndex = 3;
            ttiTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // uplinkCapacityLabel
            // 
            uplinkCapacityLabel.AutoSize = true;
            uplinkCapacityLabel.Location = new System.Drawing.Point(16, 100);
            uplinkCapacityLabel.Name = "uplinkCapacityLabel";
            uplinkCapacityLabel.Size = new Size(94, 17);
            uplinkCapacityLabel.TabIndex = 4;
            uplinkCapacityLabel.Text = "UplinkCapacity";
            // 
            // uplinkCapacityTextBox
            // 
            uplinkCapacityTextBox.Location = new System.Drawing.Point(200, 96);
            uplinkCapacityTextBox.Name = "uplinkCapacityTextBox";
            uplinkCapacityTextBox.Size = new System.Drawing.Size(96, 23);
            uplinkCapacityTextBox.TabIndex = 5;
            uplinkCapacityTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // downlinkCapacityLabel
            // 
            downlinkCapacityLabel.AutoSize = true;
            downlinkCapacityLabel.Location = new System.Drawing.Point(16, 132);
            downlinkCapacityLabel.Name = "downlinkCapacityLabel";
            downlinkCapacityLabel.Size = new Size(110, 17);
            downlinkCapacityLabel.TabIndex = 6;
            downlinkCapacityLabel.Text = "DownlinkCapacity";
            // 
            // downlinkCapacityTextBox
            // 
            downlinkCapacityTextBox.Location = new System.Drawing.Point(200, 128);
            downlinkCapacityTextBox.Name = "downlinkCapacityTextBox";
            downlinkCapacityTextBox.Size = new System.Drawing.Size(96, 23);
            downlinkCapacityTextBox.TabIndex = 7;
            downlinkCapacityTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // readBufferSizeLabel
            // 
            readBufferSizeLabel.AutoSize = true;
            readBufferSizeLabel.Location = new System.Drawing.Point(16, 164);
            readBufferSizeLabel.Name = "readBufferSizeLabel";
            readBufferSizeLabel.Size = new Size(96, 17);
            readBufferSizeLabel.TabIndex = 8;
            readBufferSizeLabel.Text = "ReadBufferSize";
            // 
            // readBufferSizeTextBox
            // 
            readBufferSizeTextBox.Location = new System.Drawing.Point(200, 160);
            readBufferSizeTextBox.Name = "readBufferSizeTextBox";
            readBufferSizeTextBox.Size = new System.Drawing.Size(96, 23);
            readBufferSizeTextBox.TabIndex = 9;
            readBufferSizeTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // writeBufferSizeLabel
            // 
            writeBufferSizeLabel.AutoSize = true;
            writeBufferSizeLabel.Location = new System.Drawing.Point(16, 196);
            writeBufferSizeLabel.Name = "writeBufferSizeLabel";
            writeBufferSizeLabel.Size = new Size(97, 17);
            writeBufferSizeLabel.TabIndex = 10;
            writeBufferSizeLabel.Text = "WriteBufferSize";
            // 
            // writeBufferSizeTextBox
            // 
            writeBufferSizeTextBox.Location = new System.Drawing.Point(200, 192);
            writeBufferSizeTextBox.Name = "writeBufferSizeTextBox";
            writeBufferSizeTextBox.Size = new System.Drawing.Size(96, 23);
            writeBufferSizeTextBox.TabIndex = 11;
            writeBufferSizeTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // congestionCheckBox
            // 
            congestionCheckBox.AutoSize = true;
            congestionCheckBox.Location = new System.Drawing.Point(16, 226);
            congestionCheckBox.Name = "congestionCheckBox";
            congestionCheckBox.Size = new Size(93, 21);
            congestionCheckBox.TabIndex = 12;
            congestionCheckBox.Text = "Congestion";
            congestionCheckBox.UseVisualStyleBackColor = true;
            // 
            // HysteriaTabPage
            // 
            HysteriaTabPage.Controls.Add(HysteriaBandwidthGroupBox);
            HysteriaTabPage.Location = new Point(4, 29);
            HysteriaTabPage.Name = "HysteriaTabPage";
            HysteriaTabPage.Padding = new System.Windows.Forms.Padding(0);
            HysteriaTabPage.Size = new System.Drawing.Size(550, 400);
            HysteriaTabPage.TabIndex = 6;
            HysteriaTabPage.Text = "Hysteria";
            HysteriaTabPage.UseVisualStyleBackColor = true;
            // 
            // HysteriaBandwidthGroupBox
            // 
            HysteriaBandwidthGroupBox.Controls.Add(HysteriaDownMbpsTextBox);
            HysteriaBandwidthGroupBox.Controls.Add(HysteriaUpMbpsTextBox);
            HysteriaBandwidthGroupBox.Location = new System.Drawing.Point(0, 16);
            HysteriaBandwidthGroupBox.Name = "HysteriaBandwidthGroupBox";
            HysteriaBandwidthGroupBox.Size = new System.Drawing.Size(550, 68);
            HysteriaBandwidthGroupBox.TabIndex = 1;
            HysteriaBandwidthGroupBox.TabStop = false;
            HysteriaBandwidthGroupBox.Text = "Bande Passante Maximale (Up/Down)";
            // 
            // HysteriaDownMbpsTextBox
            // 
            HysteriaDownMbpsTextBox.Location = new System.Drawing.Point(152, 32);
            HysteriaDownMbpsTextBox.Name = "HysteriaDownMbpsTextBox";
            HysteriaDownMbpsTextBox.Size = new System.Drawing.Size(120, 23);
            HysteriaDownMbpsTextBox.TabIndex = 1;
            // 
            // HysteriaUpMbpsTextBox
            // 
            HysteriaUpMbpsTextBox.Location = new System.Drawing.Point(16, 32);
            HysteriaUpMbpsTextBox.Name = "HysteriaUpMbpsTextBox";
            HysteriaUpMbpsTextBox.Size = new System.Drawing.Size(120, 23);
            HysteriaUpMbpsTextBox.TabIndex = 0;
            // 
            // OtherTabPage
            // 
            OtherTabPage.Controls.Add(OtherGroupBox);
            OtherGroupBox.Controls.Add(ExitWhenClosedCheckBox);
            OtherGroupBox.Controls.Add(StopWhenExitedCheckBox);
            OtherGroupBox.Controls.Add(StartWhenOpenedCheckBox);
            OtherGroupBox.Controls.Add(MinimizeWhenStartedCheckBox);
            OtherGroupBox.Controls.Add(RunAtStartupCheckBox);
            OtherGroupBox.Controls.Add(CheckUpdateWhenOpenedCheckBox);
            OtherGroupBox.Controls.Add(NoSupportDialogCheckBox);
            OtherGroupBox.Controls.Add(CheckBetaUpdateCheckBox);
            OtherGroupBox.Controls.Add(UpdateServersWhenOpenedCheckBox);
            OtherTabPage.Location = new Point(4, 29);
            OtherTabPage.Name = "OtherTabPage";
            OtherTabPage.Padding = new System.Windows.Forms.Padding(0);
            OtherTabPage.Size = new System.Drawing.Size(550, 400);
            OtherTabPage.TabIndex = 4;
            OtherTabPage.Text = "Others";
            // 
            // ExitWhenClosedCheckBox
            // 
            ExitWhenClosedCheckBox.AutoSize = true;
            ExitWhenClosedCheckBox.Location = new System.Drawing.Point(16, 14);
            ExitWhenClosedCheckBox.Name = "ExitWhenClosedCheckBox";
            ExitWhenClosedCheckBox.Size = new Size(123, 21);
            ExitWhenClosedCheckBox.TabIndex = 0;
            ExitWhenClosedCheckBox.Text = "Exit when closed";
            ExitWhenClosedCheckBox.TextAlign = ContentAlignment.MiddleRight;
            ExitWhenClosedCheckBox.UseVisualStyleBackColor = true;
            // 
            // StopWhenExitedCheckBox
            // 
            StopWhenExitedCheckBox.AutoSize = true;
            StopWhenExitedCheckBox.Location = new System.Drawing.Point(266, 14);
            StopWhenExitedCheckBox.Name = "StopWhenExitedCheckBox";
            StopWhenExitedCheckBox.Size = new Size(127, 21);
            StopWhenExitedCheckBox.TabIndex = 1;
            StopWhenExitedCheckBox.Text = "Stop when exited";
            StopWhenExitedCheckBox.TextAlign = ContentAlignment.MiddleRight;
            StopWhenExitedCheckBox.UseVisualStyleBackColor = true;
            // 
            // StartWhenOpenedCheckBox
            // 
            StartWhenOpenedCheckBox.AutoSize = true;
            StartWhenOpenedCheckBox.Location = new System.Drawing.Point(16, 46);
            StartWhenOpenedCheckBox.Name = "StartWhenOpenedCheckBox";
            StartWhenOpenedCheckBox.Size = new Size(137, 21);
            StartWhenOpenedCheckBox.TabIndex = 2;
            StartWhenOpenedCheckBox.Text = "Start when opened";
            StartWhenOpenedCheckBox.TextAlign = ContentAlignment.MiddleRight;
            StartWhenOpenedCheckBox.UseVisualStyleBackColor = true;
            // 
            // MinimizeWhenStartedCheckBox
            // 
            MinimizeWhenStartedCheckBox.AutoSize = true;
            MinimizeWhenStartedCheckBox.Location = new System.Drawing.Point(266, 46);
            MinimizeWhenStartedCheckBox.Name = "MinimizeWhenStartedCheckBox";
            MinimizeWhenStartedCheckBox.Size = new Size(158, 21);
            MinimizeWhenStartedCheckBox.TabIndex = 3;
            MinimizeWhenStartedCheckBox.Text = "Minimize when started";
            MinimizeWhenStartedCheckBox.UseVisualStyleBackColor = true;
            // 
            // RunAtStartupCheckBox
            // 
            RunAtStartupCheckBox.AutoSize = true;
            RunAtStartupCheckBox.Location = new System.Drawing.Point(16, 78);
            RunAtStartupCheckBox.Name = "RunAtStartupCheckBox";
            RunAtStartupCheckBox.Size = new Size(109, 21);
            RunAtStartupCheckBox.TabIndex = 4;
            RunAtStartupCheckBox.Text = "Run at startup";
            RunAtStartupCheckBox.UseVisualStyleBackColor = true;
            // 
            // CheckUpdateWhenOpenedCheckBox
            // 
            CheckUpdateWhenOpenedCheckBox.AutoSize = true;
            CheckUpdateWhenOpenedCheckBox.Location = new System.Drawing.Point(266, 78);
            CheckUpdateWhenOpenedCheckBox.Name = "CheckUpdateWhenOpenedCheckBox";
            CheckUpdateWhenOpenedCheckBox.Size = new Size(190, 21);
            CheckUpdateWhenOpenedCheckBox.TabIndex = 5;
            CheckUpdateWhenOpenedCheckBox.Text = "Check update when opened";
            CheckUpdateWhenOpenedCheckBox.TextAlign = ContentAlignment.MiddleRight;
            CheckUpdateWhenOpenedCheckBox.UseVisualStyleBackColor = true;
            // 
            // NoSupportDialogCheckBox
            // 
            NoSupportDialogCheckBox.AutoSize = true;
            NoSupportDialogCheckBox.Location = new System.Drawing.Point(16, 110);
            NoSupportDialogCheckBox.Name = "NoSupportDialogCheckBox";
            NoSupportDialogCheckBox.Size = new Size(174, 21);
            NoSupportDialogCheckBox.TabIndex = 6;
            NoSupportDialogCheckBox.Text = "Disable Support Warning";
            NoSupportDialogCheckBox.UseVisualStyleBackColor = true;
            // 
            // CheckBetaUpdateCheckBox
            // 
            CheckBetaUpdateCheckBox.AutoSize = true;
            CheckBetaUpdateCheckBox.Location = new System.Drawing.Point(266, 110);
            CheckBetaUpdateCheckBox.Name = "CheckBetaUpdateCheckBox";
            CheckBetaUpdateCheckBox.Size = new Size(137, 21);
            CheckBetaUpdateCheckBox.TabIndex = 7;
            CheckBetaUpdateCheckBox.Text = "Check Beta update";
            CheckBetaUpdateCheckBox.TextAlign = ContentAlignment.MiddleRight;
            CheckBetaUpdateCheckBox.UseVisualStyleBackColor = true;
            // 
            // UpdateServersWhenOpenedCheckBox
            // 
            UpdateServersWhenOpenedCheckBox.AutoSize = true;
            UpdateServersWhenOpenedCheckBox.Location = new System.Drawing.Point(16, 142);
            UpdateServersWhenOpenedCheckBox.Name = "UpdateServersWhenOpenedCheckBox";
            UpdateServersWhenOpenedCheckBox.Size = new Size(200, 21);
            UpdateServersWhenOpenedCheckBox.TabIndex = 8;
            UpdateServersWhenOpenedCheckBox.Text = "Update Servers when opened";
            UpdateServersWhenOpenedCheckBox.TextAlign = ContentAlignment.MiddleRight;
            UpdateServersWhenOpenedCheckBox.UseVisualStyleBackColor = true;
            // 
            // AioDNSTabPage
            // 
            AioDNSTabPage.Controls.Add(AioDNSGroupBox);
            AioDNSGroupBox.Controls.Add(ChinaDNSLabel);
            AioDNSGroupBox.Controls.Add(ChinaDNSTextBox);
            AioDNSGroupBox.Controls.Add(OtherDNSLabel);
            AioDNSGroupBox.Controls.Add(OtherDNSTextBox);
            AioDNSTabPage.Location = new Point(4, 29);
            AioDNSTabPage.Name = "AioDNSTabPage";
            AioDNSTabPage.Padding = new System.Windows.Forms.Padding(0);
            AioDNSTabPage.Size = new System.Drawing.Size(550, 400);
            AioDNSTabPage.TabIndex = 5;
            AioDNSTabPage.Text = "AioDNS";
            AioDNSTabPage.UseVisualStyleBackColor = true;
            // 
            // ChinaDNSLabel
            // 
            ChinaDNSLabel.AutoSize = true;
            ChinaDNSLabel.Location = new System.Drawing.Point(16, 16);
            ChinaDNSLabel.Name = "ChinaDNSLabel";
            ChinaDNSLabel.Size = new Size(70, 17);
            ChinaDNSLabel.TabIndex = 0;
            ChinaDNSLabel.Text = "China DNS";
            // 
            // ChinaDNSTextBox
            // 
            ChinaDNSTextBox.Location = new System.Drawing.Point(200, 12);
            ChinaDNSTextBox.Name = "ChinaDNSTextBox";
            ChinaDNSTextBox.Size = new System.Drawing.Size(280, 23);
            ChinaDNSTextBox.TabIndex = 1;
            ChinaDNSTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // OtherDNSLabel
            // 
            OtherDNSLabel.AutoSize = true;
            OtherDNSLabel.Location = new System.Drawing.Point(16, 48);
            OtherDNSLabel.Name = "OtherDNSLabel";
            OtherDNSLabel.Size = new Size(71, 17);
            OtherDNSLabel.TabIndex = 2;
            OtherDNSLabel.Text = "Other DNS";
            // 
            // OtherDNSTextBox
            // 
            OtherDNSTextBox.Location = new System.Drawing.Point(200, 44);
            OtherDNSTextBox.Name = "OtherDNSTextBox";
            OtherDNSTextBox.Size = new System.Drawing.Size(280, 23);
            OtherDNSTextBox.TabIndex = 3;
            OtherDNSTextBox.TextAlign = HorizontalAlignment.Center;
            // 
            // ControlButton
            // 
            ControlButton.Anchor = AnchorStyles.Right;
            ControlButton.Location = new Point(431, 332);
            ControlButton.Margin = new System.Windows.Forms.Padding(0, 8, 7, 8);
            ControlButton.Name = "ControlButton";
            ControlButton.Size = new System.Drawing.Size(96, 32);
            ControlButton.TabIndex = 1;
            ControlButton.Text = "Save";
            ControlButton.Click += ControlButton_Click;
            // 
            // errorProvider
            // 
            errorProvider.BlinkStyle = ErrorBlinkStyle.NeverBlink;
            errorProvider.ContainerControl = this;
            // 
            // tableLayoutPanel1
            // 
            tableLayoutPanel1.ColumnCount = 1;
            tableLayoutPanel1.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100F));
            tableLayoutPanel1.Controls.Add(TabControl);
            tableLayoutPanel1.Controls.Add(ControlButton);
            tableLayoutPanel1.Dock = DockStyle.Fill;
            tableLayoutPanel1.Location = new Point(0, 0);
            tableLayoutPanel1.Padding = new System.Windows.Forms.Padding(9);
            tableLayoutPanel1.Name = "tableLayoutPanel1";
            tableLayoutPanel1.RowCount = 2;
            tableLayoutPanel1.RowStyles.Add(new RowStyle(SizeType.Absolute, 439F));
            tableLayoutPanel1.RowStyles.Add(new RowStyle(SizeType.Absolute, 48F));
            tableLayoutPanel1.Size = new System.Drawing.Size(582, 505);
            tableLayoutPanel1.TabIndex = 10;
            tableLayoutPanel1.Paint += tableLayoutPanel1_Paint;
            // 
            // GeneralGroupBox
            // 
            GeneralGroupBox.Location = new System.Drawing.Point(0, 124);
            GeneralGroupBox.Size = new System.Drawing.Size(550, 240);
            GeneralGroupBox.Name = "GeneralGroupBox";
            GeneralGroupBox.TabStop = false;
            GeneralGroupBox.Text = "";
            // 
            // NFGroupBox
            // 
            NFGroupBox.Location = new System.Drawing.Point(0, 16);
            NFGroupBox.Size = new System.Drawing.Size(550, 272);
            NFGroupBox.Name = "NFGroupBox";
            NFGroupBox.TabStop = false;
            NFGroupBox.Text = "";
            // 
            // V2RayGroupBox
            // 
            V2RayGroupBox.Location = new System.Drawing.Point(0, 16);
            V2RayGroupBox.Size = new System.Drawing.Size(550, 112);
            V2RayGroupBox.Name = "V2RayGroupBox";
            V2RayGroupBox.TabStop = false;
            V2RayGroupBox.Text = "";
            // 
            // OtherGroupBox
            // 
            OtherGroupBox.Location = new System.Drawing.Point(0, 16);
            OtherGroupBox.Size = new System.Drawing.Size(550, 176);
            OtherGroupBox.Name = "OtherGroupBox";
            OtherGroupBox.TabStop = false;
            OtherGroupBox.Text = "";
            // 
            // AioDNSGroupBox
            // 
            AioDNSGroupBox.Location = new System.Drawing.Point(0, 16);
            AioDNSGroupBox.Size = new System.Drawing.Size(550, 80);
            AioDNSGroupBox.Name = "AioDNSGroupBox";
            AioDNSGroupBox.TabStop = false;
            AioDNSGroupBox.Text = "";
            // 
            // SettingForm
            // 
            AutoScaleDimensions = new SizeF(96F, 96F);
            AutoScaleMode = AutoScaleMode.Dpi;
            AutoSizeMode = AutoSizeMode.GrowAndShrink;
            ClientSize = new Size(582, 505);
            Controls.Add(tableLayoutPanel1);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            Name = "SettingForm";
            StartPosition = FormStartPosition.CenterParent;
            Text = "Settings";
            Load += SettingForm_Load;
            TabControl.ResumeLayout(false);
            GeneralTabPage.ResumeLayout(false);
            GeneralTabPage.PerformLayout();
            PortGroupBox.ResumeLayout(false);
            PortGroupBox.PerformLayout();
            NFTabPage.ResumeLayout(false);
            NFTabPage.PerformLayout();
            WinTUNTabPage.ResumeLayout(false);
            WinTUNGroupBox.ResumeLayout(false);
            WinTUNGroupBox.PerformLayout();
            v2rayTabPage.ResumeLayout(false);
            v2rayTabPage.PerformLayout();
            KCPGroupBox.ResumeLayout(false);
            KCPGroupBox.PerformLayout();
            HysteriaTabPage.ResumeLayout(false);
            HysteriaBandwidthGroupBox.ResumeLayout(false);
            HysteriaBandwidthGroupBox.PerformLayout();
            OtherTabPage.ResumeLayout(false);
            OtherTabPage.PerformLayout();
            AioDNSTabPage.ResumeLayout(false);
            AioDNSTabPage.PerformLayout();
            ((ISupportInitialize)errorProvider).EndInit();
            tableLayoutPanel1.ResumeLayout(false);
            ResumeLayout(false);

        }
        private System.Windows.Forms.GroupBox AioDNSGroupBox;
        private System.Windows.Forms.GroupBox OtherGroupBox;
        private System.Windows.Forms.GroupBox V2RayGroupBox;
        private System.Windows.Forms.GroupBox NFGroupBox;
        private System.Windows.Forms.GroupBox GeneralGroupBox;
        private System.Windows.Forms.CheckBox EnableFragmentBox;
        private System.Windows.Forms.TextBox StartedPingIntervalTextBox;

        #endregion

        private System.Windows.Forms.TabControl TabControl;
        private System.Windows.Forms.TabPage GeneralTabPage;
        private System.Windows.Forms.TabPage NFTabPage;
        private System.Windows.Forms.TabPage WinTUNTabPage;
        private System.Windows.Forms.TabPage v2rayTabPage;
        private System.Windows.Forms.GroupBox PortGroupBox;
        private System.Windows.Forms.CheckBox AllowDevicesCheckBox;
        private System.Windows.Forms.Label Socks5PortLabel;
        private System.Windows.Forms.TextBox Socks5PortTextBox;
        private System.Windows.Forms.GroupBox WinTUNGroupBox;
        private System.Windows.Forms.CheckBox ProxyDNSCheckBox;
        private System.Windows.Forms.CheckBox UseCustomDNSCheckBox;
        private System.Windows.Forms.Label TUNTAPDNSLabel;
        private System.Windows.Forms.TextBox TUNTAPDNSTextBox;
        private System.Windows.Forms.Label TUNTAPGatewayLabel;
        private System.Windows.Forms.TextBox TUNTAPGatewayTextBox;
        private System.Windows.Forms.CheckBox EnableIPv6CheckBox;
        private System.Windows.Forms.Label TUNTAPIPv6AddressLabel;
        private System.Windows.Forms.TextBox TUNTAPIPv6AddressTextBox;
        private System.Windows.Forms.Label TUNTAPIPv6GatewayLabel;
        private System.Windows.Forms.TextBox TUNTAPIPv6GatewayTextBox;
        private System.Windows.Forms.Label TUNTAPIPv6PrefixLabel;
        private System.Windows.Forms.TextBox TUNTAPIPv6PrefixTextBox;
        private System.Windows.Forms.Label TUNTAPNetmaskLabel;
        private System.Windows.Forms.TextBox TUNTAPNetmaskTextBox;
        private System.Windows.Forms.Label TUNTAPAddressLabel;
        private System.Windows.Forms.TextBox TUNTAPAddressTextBox;
        private System.Windows.Forms.Button GlobalBypassIPsButton;
        private System.Windows.Forms.CheckBox FilterDNSCheckBox;
        private System.Windows.Forms.Button ControlButton;
        private System.Windows.Forms.TabPage OtherTabPage;
        private System.Windows.Forms.CheckBox UpdateServersWhenOpenedCheckBox;
        private System.Windows.Forms.CheckBox RunAtStartupCheckBox;
        private System.Windows.Forms.CheckBox MinimizeWhenStartedCheckBox;
        private System.Windows.Forms.CheckBox CheckBetaUpdateCheckBox;
        private System.Windows.Forms.CheckBox CheckUpdateWhenOpenedCheckBox;
        private System.Windows.Forms.CheckBox StartWhenOpenedCheckBox;
        private System.Windows.Forms.CheckBox StopWhenExitedCheckBox;
        private System.Windows.Forms.CheckBox ExitWhenClosedCheckBox;
        private System.Windows.Forms.Label LanguageLabel;
        private System.Windows.Forms.ComboBox LanguageComboBox;
        private System.Windows.Forms.Label DetectionTickLabel;
        private System.Windows.Forms.TextBox DetectionTickTextBox;
        private System.Windows.Forms.Label StartedPingLabel;
        private System.Windows.Forms.Label STUNServerLabel;
        private System.Windows.Forms.ComboBox STUN_ServerComboBox;
        private System.Windows.Forms.Label ProfileCountLabel;
        private System.Windows.Forms.TextBox ProfileCountTextBox;
        private System.Windows.Forms.GroupBox KCPGroupBox;
        private System.Windows.Forms.CheckBox congestionCheckBox;
        private System.Windows.Forms.CheckBox TLSAllowInsecureCheckBox;
        private System.Windows.Forms.Label mtuLabel;
        private System.Windows.Forms.TextBox mtuTextBox;
        private System.Windows.Forms.Label writeBufferSizeLabel;
        private System.Windows.Forms.TextBox writeBufferSizeTextBox;
        private System.Windows.Forms.Label readBufferSizeLabel;
        private System.Windows.Forms.TextBox readBufferSizeTextBox;
        private System.Windows.Forms.Label downlinkCapacityLabel;
        private System.Windows.Forms.TextBox downlinkCapacityTextBox;
        private System.Windows.Forms.Label uplinkCapacityLabel;
        private System.Windows.Forms.TextBox uplinkCapacityTextBox;
        private System.Windows.Forms.Label ttiLabel;
        private System.Windows.Forms.TextBox ttiTextBox;
        private System.Windows.Forms.CheckBox UseMuxCheckBox;
        private System.Windows.Forms.TabPage AioDNSTabPage;
        private System.Windows.Forms.Label OtherDNSLabel;
        private System.Windows.Forms.Label ChinaDNSLabel;
        private System.Windows.Forms.TextBox OtherDNSTextBox;
        private System.Windows.Forms.TextBox ChinaDNSTextBox;
        private System.Windows.Forms.TextBox DNSHijackHostTextBox;
        private System.Windows.Forms.Label ServerPingTypeLabel;
        private System.Windows.Forms.RadioButton TCPingRadioBtn;
        private System.Windows.Forms.RadioButton ICMPingRadioBtn;
        private System.Windows.Forms.CheckBox FilterICMPCheckBox;
        private System.Windows.Forms.CheckBox ChildProcessHandleCheckBox;
        private System.Windows.Forms.TextBox ICMPDelayTextBox;
        private System.Windows.Forms.Label ICMPDelayLabel;
        private System.Windows.Forms.CheckBox NoSupportDialogCheckBox;
        private System.Windows.Forms.Label DNSHijackLabel;
        private System.Windows.Forms.CheckBox HandleProcDNSCheckBox;
        private System.Windows.Forms.CheckBox FilterTCPCheckBox;
        private System.Windows.Forms.CheckBox FilterUDPCheckBox;
        private System.Windows.Forms.CheckBox DNSProxyCheckBox;
        private ErrorProvider errorProvider;
        private TextBox OutboundDNSTextBox;
        private Label OutboundDNSLabel;
        private Label DefFingerprintLabel;
        private ComboBox DefFingerprintComboBox;
        private TabPage HysteriaTabPage;
        private TableLayoutPanel tableLayoutPanel1;
        private GroupBox HysteriaBandwidthGroupBox;
        private TextBox HysteriaDownMbpsTextBox;
        private TextBox HysteriaUpMbpsTextBox;
    }
}
