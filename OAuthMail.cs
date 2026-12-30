using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using Google.Apis.Auth.OAuth2;
using Google.Apis.Auth.OAuth2.Flows;
using Google.Apis.Util.Store;
using Microsoft.Identity.Client;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;
using MailKit;
using MailKit.Security;
using MailKit.Net.Imap;

partial class MetroApps
{
    static void Protect(string path, byte[] data)
    {
        var temp = path + Guid.NewGuid().ToString("N");
        File.WriteAllBytes(temp, ProtectedData.Protect(data, null, DataProtectionScope.CurrentUser));
        if (File.Exists(path)) File.Replace(temp, path, null); else File.Move(temp, path);
    }
    static byte[] Unlock(string path) => ProtectedData.Unprotect(File.ReadAllBytes(path), null, DataProtectionScope.CurrentUser);
    sealed class TokenStore : IDataStore
    {
        readonly string path;
        public TokenStore(string file) { path = file; }
        public Task StoreAsync<T>(string key, T value) { Protect(path, Encoding.UTF8.GetBytes(JsonConvert.SerializeObject(value))); return Task.CompletedTask; }
        public Task<T> GetAsync<T>(string key) => Task.FromResult(File.Exists(path) ? JsonConvert.DeserializeObject<T>(Encoding.UTF8.GetString(Unlock(path))) : default(T));
        public Task DeleteAsync<T>(string key) => ClearAsync();
        public Task ClearAsync() { File.Delete(path); return Task.CompletedTask; }
    }
    static string Publisher(bool gmail)
    {
        using (var stream = typeof(MetroApps).Assembly.GetManifestResourceStream(gmail ? "Metro.Google" : "Metro.Microsoft"))
        {
            if (stream == null) return null;
            using (var reader = new StreamReader(stream)) return reader.ReadToEnd().Trim();
        }
    }
    static async Task<string> GmailAddress(string token, CancellationToken ct)
    {
        using (var client = new System.Net.Http.HttpClient(new System.Net.Http.HttpClientHandler { AllowAutoRedirect = false }))
        {
            client.DefaultRequestHeaders.Authorization = new System.Net.Http.Headers.AuthenticationHeaderValue("Bearer", token);
            using (var response = await client.GetAsync("https://gmail.googleapis.com/gmail/v1/users/me/profile", ct))
            {
                response.EnsureSuccessStatusCode();
                return (string)JObject.Parse(await response.Content.ReadAsStringAsync())["emailAddress"];
            }
        }
    }
    static string Cache(Profile p) => Local("oauth-" + Guid.ParseExact(p.Key, "N").ToString("N"));
    static void Endpoints(Profile p)
    {
        if (p.Provider == null) return;
        if (p.Provider != "Gmail" && p.Provider != "Outlook.com" && p.Provider != "Microsoft 365") throw new FormatException();
        bool google = p.Provider == "Gmail";
        p.Inbox = google ? "imap.gmail.com" : "outlook.office365.com";
        p.Outgoing = google ? "smtp.gmail.com" : p.Provider == "Outlook.com" ? "smtp-mail.outlook.com" : "smtp.office365.com";
        p.Port = google ? 465 : 587;
        p.User = p.Address;
    }
    static Profile LoadProfile()
    {
        var p = new JavaScriptSerializer().Deserialize<Profile>(File.ReadAllText(Local("mail-server.json")));
        Endpoints(p); return p;
    }
    static void RemoveCache(Profile p)
    {
        if (p?.Provider == null) return;
        File.Delete(Cache(p)); File.Delete(Cache(p) + ".client");
    }
    void Commit(Profile p)
    {
        File.Delete(Local("mail-tile.bin"));
        if (p == null) File.Delete(Local("mail-server.json")); else Save(Local("mail-server.json"), new JavaScriptSerializer().Serialize(p));
        var old = profile; profile = p;
        try { RemoveCache(old); } catch (IOException) { }
    }
    static async Task<string> Access(Profile p, bool interactive, CancellationToken ct)
    {
        string path = Cache(p);
        if (p.Provider == "Gmail")
        {
            var store = new TokenStore(path);
            var init = new GoogleAuthorizationCodeFlow.Initializer
            {
                ClientSecrets = new ClientSecrets { ClientId = p.ClientId, ClientSecret = Encoding.UTF8.GetString(Unlock(path + ".client")) },
                DataStore = store,
                Scopes = new[] { "https://mail.google.com/" },
                LoginHint = p.Address,
                Prompt = "consent"
            };
            if (interactive)
            {
                var login = await GoogleWebAuthorizationBroker.AuthorizeAsync(init, init.Scopes, p.Key, true, ct, store, null);
                return await login.GetAccessTokenForRequestAsync(null, ct);
            }
            using (var flow = new GoogleAuthorizationCodeFlow(init))
            {
                var token = await flow.LoadTokenAsync(p.Key, ct);
                if (token == null) throw new InvalidOperationException();
                return await new UserCredential(flow, p.Key, token).GetAccessTokenForRequestAsync(null, ct);
            }
        }
        var client = PublicClientApplicationBuilder.Create(Guid.Parse(p.ClientId).ToString()).WithAuthority("https://login.microsoftonline.com/common").WithRedirectUri("http://localhost").Build();
        client.UserTokenCache.SetBeforeAccess(a => { if (File.Exists(path)) a.TokenCache.DeserializeMsalV3(Unlock(path)); });
        client.UserTokenCache.SetAfterAccess(a => { if (a.HasStateChanged) Protect(path, a.TokenCache.SerializeMsalV3()); });
        string[] scopes = { "https://outlook.office.com/IMAP.AccessAsUser.All", "https://outlook.office.com/SMTP.Send" };
        if (interactive)
        {
            var request = client.AcquireTokenInteractive(scopes).WithUseEmbeddedWebView(false);
            if (!string.IsNullOrEmpty(p.Address)) request = request.WithLoginHint(p.Address);
            var result = await request.ExecuteAsync(ct);
            if (string.IsNullOrEmpty(p.Address)) p.Address = result.Account.Username;
            return result.AccessToken;
        }
        var account = (await client.GetAccountsAsync()).Single();
        return (await client.AcquireTokenSilent(scopes, account).ExecuteAsync(ct)).AccessToken;
    }
    async Task Login(IMailService service, CancellationToken ct)
    {
        if (profile.Provider == null) await service.AuthenticateAsync(profile.User, sessionPassword.Password, ct);
        else await service.AuthenticateAsync(new SaslMechanismOAuth2(profile.Address, await Access(profile, false, ct)), ct);
    }
    static void PublishTile(System.Collections.Generic.IList<IMessageSummary> items)
    {
        string Clean(string s) => new string((s ?? "").Where(c => !char.IsControl(c)).Take(160).ToArray());
        var lines = items.Reverse().Where(x => x.Envelope != null).Take(3).Select(x =>
        {
            var sender = x.Envelope.From.Mailboxes.FirstOrDefault();
            return Clean(string.IsNullOrWhiteSpace(sender?.Name) ? sender?.Address : sender.Name) + "\t" + Clean(x.Envelope.Subject ?? Tr("(No subject)", "(件名なし)"));
        });
        Protect(Local("mail-tile.bin"), Encoding.Unicode.GetBytes(string.Join("\n", lines)));
    }
    static async Task SyncTile(CancellationToken ct)
    {
        var p = LoadProfile();
        if (p.Provider == null) return;
        var auth = await Access(p, false, ct);
        using (var imap = new ImapClient())
        {
            await imap.ConnectAsync(p.Inbox, 993, SecureSocketOptions.SslOnConnect, ct);
            await imap.AuthenticateAsync(new SaslMechanismOAuth2(p.Address, auth), ct);
            await imap.Inbox.OpenAsync(FolderAccess.ReadOnly, ct);
            var items = await Latest(imap.Inbox, ct);
            if (LoadProfile().Key == p.Key) PublishTile(items);
        }
    }
    async Task ConnectProvider(string provider, string address, string id)
    {
        var p = new Profile { Provider = provider, Address = string.IsNullOrWhiteSpace(address) ? null : MimeKit.MailboxAddress.Parse(address.Trim()).Address, Key = Guid.NewGuid().ToString("N") };
        Endpoints(p);
        try
        {
            if (provider == "Gmail")
            {
                string registration = Publisher(true);
                if (registration == null)
                {
                    var picker = new Microsoft.Win32.OpenFileDialog { Filter = "Google Desktop OAuth client|*.json" };
                    if (picker.ShowDialog(this) != true) throw new OperationCanceledException();
                    registration = File.ReadAllText(picker.FileName);
                }
                var config = JObject.Parse(registration)["installed"];
                p.ClientId = (string)config["client_id"];
                if (!p.ClientId.EndsWith(".apps.googleusercontent.com", StringComparison.Ordinal)) throw new FormatException();
                Protect(Cache(p) + ".client", Encoding.UTF8.GetBytes((string)config["client_secret"]));
            }
            else p.ClientId = Guid.Parse(Publisher(false) ?? id.Trim()).ToString();
            using (var timeout = CancellationTokenSource.CreateLinkedTokenSource(closing.Token))
            {
                timeout.CancelAfter(180000);
                var token = await Access(p, true, timeout.Token);
                if (provider == "Gmail" && p.Address == null) p.Address = await GmailAddress(token, timeout.Token);
                p.User = p.Address = MimeKit.MailboxAddress.Parse(p.Address).Address;
                using (var imap = new ImapClient())
                {
                    await imap.ConnectAsync(p.Inbox, 993, SecureSocketOptions.SslOnConnect, timeout.Token);
                    await imap.AuthenticateAsync(new SaslMechanismOAuth2(p.Address, token), timeout.Token);
                }
            }
            Commit(p); sessionPassword?.Clear();
        }
        catch { if (profile != p) RemoveCache(p); throw; }
    }
}
