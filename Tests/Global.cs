using System.Security.Cryptography;
using System.Text;
using Microsoft.VisualStudio.TestTools.UnitTesting;

namespace Tests;

[TestClass]
public class Global
{
    [TestMethod]
    public void VLESS_UUID5()
    {
        // https://github.com/XTLS/Xray-core/discussions/715
        var bytes = new byte[16];
        var source = bytes.Concat(Encoding.UTF8.GetBytes("example")).ToArray();
        var hash = SHA1.HashData(source).Take(16).ToArray();

        hash[6] = (byte)((hash[6] & 0x0f) | (5 << 4));
        hash[8] = (byte)((hash[8] & (0xff >> 2)) | (0x02 << 6));

        var result = Convert.ToHexString(hash).ToLowerInvariant().Insert(8, "-").Insert(13, "-").Insert(18, "-").Insert(23, "-");
        Assert.AreEqual("feb54431-301b-52bb-a6dd-e1e93e81bb9e", result);
    }
}
