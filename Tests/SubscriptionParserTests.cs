using System.Text;
using Microsoft.VisualStudio.TestTools.UnitTesting;
using Netch.Models;
using Netch.Utils;

namespace Tests;

[TestClass]
public class SubscriptionParserTests
{
    private static string B64(string s) => Convert.ToBase64String(Encoding.UTF8.GetBytes(s));

    [TestMethod]
    public void SafeDecodeBase64_PlainLinksPassThrough()
    {
        const string text = "vless://a@b:1#x\ntrojan://p@c:2#y";
        Assert.AreSame(text, SubscriptionParser.SafeDecodeBase64(text));
    }

    [TestMethod]
    public void SafeDecodeBase64_HandlesLineWrappedUnpaddedUrlSafe()
    {
        var links = "ss://YWVzLTEyOC1nY206cGFzcw@1.2.3.4:8388#节点一\nvless://uuid@example.com:443?security=tls#n2";
        var encoded = B64(links).TrimEnd('=').Replace('+', '-').Replace('/', '_');
        var wrapped = string.Join("\r\n", Enumerable.Range(0, (encoded.Length + 75) / 76).Select(i => encoded.Substring(i * 76, Math.Min(76, encoded.Length - i * 76))));

        Assert.AreEqual(links, SubscriptionParser.SafeDecodeBase64(wrapped));
    }

    [TestMethod]
    public void SafeDecodeBase64_NonUtf8ReturnsInput()
    {
        var garbage = Convert.ToBase64String(new byte[] { 0xff, 0xfe, 0xfd, 0x80 });
        Assert.AreSame(garbage, SubscriptionParser.SafeDecodeBase64(garbage));
    }

    [TestMethod]
    public void ParseSubscriptionInfo_Standard()
    {
        var info = SubscriptionParser.ParseSubscriptionInfo("upload=1024; download=2048; total=10737418240; expire=1704054600")!;
        Assert.AreEqual(1024, info.Upload);
        Assert.AreEqual(2048, info.Download);
        Assert.AreEqual(10737418240, info.Total);
        Assert.AreEqual(DateTimeOffset.FromUnixTimeSeconds(1704054600), info.Expire);
        Assert.AreEqual(3072, info.Used);
    }

    [TestMethod]
    public void ParseSubscriptionInfo_TolerantOfNoiseAndUnlimited()
    {
        var info = SubscriptionParser.ParseSubscriptionInfo("upload=1.9;;download=2; total=0; expire=; junk;")!;
        Assert.AreEqual(1, info.Upload);
        Assert.AreEqual(2, info.Download);
        Assert.IsNull(info.Total);
        Assert.IsNull(info.Expire);

        Assert.IsNull(SubscriptionParser.ParseSubscriptionInfo("download=2; total=3"));
        Assert.IsNull(SubscriptionParser.ParseSubscriptionInfo("upload=-1; download=2"));
        Assert.IsNull(SubscriptionParser.ParseSubscriptionInfo("upload=1; download=2; expire=99999999999999")!.Expire);
    }

    [TestMethod]
    public void ParseTitle_PrefersProfileTitleThenContentDisposition()
    {
        var headers = new Dictionary<string, string> { ["profile-title"] = "base64:" + B64("我的机场").TrimEnd('='), ["content-disposition"] = "attachment; filename=\"x.txt\"" };
        Assert.AreEqual("我的机场", SubscriptionParser.ParseTitle(headers));

        headers = new Dictionary<string, string> { ["content-disposition"] = "attachment; filename=\"plain.txt\"; filename*=UTF-8''%E4%B8%AD%E6%96%87" };
        Assert.AreEqual("中文", SubscriptionParser.ParseTitle(headers));

        headers = new Dictionary<string, string> { ["content-disposition"] = "attachment; filename=\"plain.txt\"" };
        Assert.AreEqual("plain.txt", SubscriptionParser.ParseTitle(headers));

        headers = new Dictionary<string, string> { ["profile-title"] = "base64:!!!" };
        Assert.AreEqual(string.Empty, SubscriptionParser.ParseTitle(headers));
    }

    [TestMethod]
    public void ParseHeadersFromContent_AndMerge()
    {
        var body = "#profile-title: Body Title\n//profile-update-interval: 12\n#not a header\nvless://a@b:1";
        var content = SubscriptionParser.ParseHeadersFromContent(body);
        var merged = SubscriptionParser.MergeHeaders(new Dictionary<string, string> { ["Profile-Title"] = "Response Title", ["Server"] = "nginx" }, content);

        Assert.AreEqual("Response Title", merged["profile-title"]);
        Assert.AreEqual(12, SubscriptionParser.ParseUpdateIntervalHours(merged));
        Assert.IsFalse(merged.ContainsKey("server"));
    }

    [TestMethod]
    public void ParseUpdateInterval_RejectsNonPositive()
    {
        Assert.IsNull(SubscriptionParser.ParseUpdateIntervalHours(new Dictionary<string, string> { ["profile-update-interval"] = "0" }));
        Assert.IsNull(SubscriptionParser.ParseUpdateIntervalHours(new Dictionary<string, string> { ["profile-update-interval"] = "1.5" }));
    }

    [TestMethod]
    public void IsSubscriptionLink_DistinguishesHttpProxyLinks()
    {
        Assert.IsTrue(SubscriptionParser.IsSubscriptionLink("https://sub.example.com/api/v1/client/subscribe?token=abc"));
        Assert.IsFalse(SubscriptionParser.IsSubscriptionLink("http://user:pass@1.2.3.4:8080"));
        Assert.IsFalse(SubscriptionParser.IsSubscriptionLink("http://1.2.3.4:8080/"));
        Assert.IsFalse(SubscriptionParser.IsSubscriptionLink("vless://a@b:1"));
    }

    [TestMethod]
    public async Task ExpandLinks_ReplacesNestedAndDropsFailures()
    {
        var text = "vless://a@b:1#x\nhttps://s.example.com/ok\nhttps://s.example.com/fail";
        var expanded = await SubscriptionParser.ExpandLinksAsync(text, (url, _) =>
            url.EndsWith("/ok") ? Task.FromResult(B64("trojan://p@c:2#y")) : Task.FromException<string>(new HttpRequestException("boom")));

        Assert.AreEqual("vless://a@b:1#x\ntrojan://p@c:2#y\n", expanded);
    }

    [TestMethod]
    public void Subscription_AutoUpdateDue()
    {
        var now = DateTimeOffset.UtcNow;
        var sub = new Subscription { ProviderUpdateInterval = 12, LastUpdate = now.AddHours(-13).ToUnixTimeSeconds() };
        Assert.IsTrue(sub.IsAutoUpdateDue(now));

        sub.UpdateInterval = 24;
        Assert.IsFalse(sub.IsAutoUpdateDue(now));

        sub.UpdateInterval = -1;
        Assert.IsFalse(sub.IsAutoUpdateDue(now));

        Assert.IsFalse(new Subscription().IsAutoUpdateDue(now));
        Assert.IsTrue(new Subscription { UpdateInterval = 6 }.IsAutoUpdateDue(now));
    }

    [TestMethod]
    public void ApplyMetadata_ClearsStaleUsageWhenHeaderMissing()
    {
        var sub = new Subscription();
        SubscriptionUtil.ApplyMetadata(sub, new Dictionary<string, string> { ["subscription-userinfo"] = "upload=1; download=2; total=3; expire=1704054600", ["profile-update-interval"] = "6" });
        Assert.AreEqual(3, sub.Total);
        Assert.AreEqual(6, sub.ProviderUpdateInterval);
        Assert.IsNotNull(sub.LastUpdate);

        SubscriptionUtil.ApplyMetadata(sub, new Dictionary<string, string>());
        Assert.IsNull(sub.Total);
        Assert.IsNull(sub.ProviderUpdateInterval);
    }

    [TestMethod]
    public void FormatBytes()
    {
        Assert.AreEqual("512 B", SubscriptionParser.FormatBytes(512));
        Assert.AreEqual("1.5 GB", SubscriptionParser.FormatBytes(1610612736));
    }
}

[TestClass]
public class IpInfoUtilTests
{
    private static IpInfoUtil.IpInfo? P(string json) => IpInfoUtil.Parse(System.Text.Json.JsonDocument.Parse(json).RootElement);

    [TestMethod]
    public void Parse_ProviderShapes()
    {
        Assert.AreEqual(new IpInfoUtil.IpInfo("1.2.3.4", "JP"), P("""{"ip":"1.2.3.4","success":true,"country_code":"JP"}"""));
        Assert.AreEqual("US", P("""{"ip":"1.2.3.4","country":"us"}""")!.CountryCode);
        Assert.AreEqual("DE", P("""{"ip":"1.2.3.4","country":"Germany","country_iso":"DE"}""")!.CountryCode);
        Assert.IsNull(P("""{"ip":"1.2.3.4","country":"Germany"}"""));
        Assert.IsNull(P("""{"ip":"1.2.3.4","success":false,"country_code":"JP"}"""));
        Assert.IsNull(P("""{"country_code":"JP"}"""));
        Assert.IsNull(P("[]"));
    }
}

[TestClass]
public class I18NTests
{
    [TestMethod]
    public void ZhCN_LoadsAndTranslatesNewStrings()
    {
        i18N.Load("zh-CN");
        Assert.AreEqual("已用流量", i18N.Translate("Usage"));
        Assert.AreEqual("从 {0} 更新服务器失败", i18N.Translate("Update servers failed from {0}"));
    }
}
