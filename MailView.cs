using System;
using System.Linq;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Collections.Generic;
using MailKit;
using MailKit.Net.Imap;
using MailKit.Net.Smtp;
using MailKit.Security;
using MimeKit;

partial class MetroApps
{
    sealed class Profile
    {
        public string Provider { get; set; }
        public string Key { get; set; }
        public string ClientId { get; set; }
        public string Address { get; set; }
        public string User { get; set; }
        public string Inbox { get; set; }
        public string Outgoing { get; set; }
        public int Port { get; set; }
    }
    Profile profile;
    PasswordBox sessionPassword;
    Grid mailPage, accountOverlay;
    StackPanel mailFolders, draftList;
    Grid inboxPanel;
    bool mailBusy;
    readonly CancellationTokenSource closing = new CancellationTokenSource();
    static MimeMessage Compose(string sender, string recipients, string title, string text)
    {
        var mail = new MimeMessage();
        mail.From.Add(MailboxAddress.Parse(sender));
        mail.To.AddRange(InternetAddressList.Parse(recipients));
        if (!mail.To.Mailboxes.Any()) throw new FormatException();
        mail.Subject = title;
        mail.Body = new TextPart("plain") { Text = text };
        return mail;
    }
    static string Plain(MimeMessage mail)
    {
        if (mail.TextBody != null) return mail.TextBody;
        if (mail.HtmlBody == null) return "No plain text available.";
        return new MimeKit.Text.HtmlToText().Convert(mail.HtmlBody);
    }
    static string AccountHost(TextBox box)
    {
        var host = box.Text.Trim();
        if (Uri.CheckHostName(host) != UriHostNameType.Dns || !host.Contains(".")) throw new FormatException();
        return host;
    }
    void SetupMail(Grid page, StackPanel folders, StackPanel drafts, StackPanel tools)
    {
        mailPage = page; mailFolders = folders; draftList = drafts;
        try
        {
            if (File.Exists(Local("mail-server.json"))) profile = LoadProfile();
        }
        catch { profile = null; }
        Closed += delegate { closing.Cancel(); if (sessionPassword != null) sessionPassword.Clear(); };
        Command(tools, "\uE724", "Send", SendMail, "#0072C6");
        Pad(Command(folders, "\uE715", "Receive", ReceiveMail), 0, 0, 0, 22);
        Pad(Command(folders, "\uE713", "Settings", Account), 0, 0, 0, 22);
        Command(bar, "\uE72C", "Sync", delegate { ToggleBar(); ReceiveMail(); });
        Command(bar, "\uE713", "Account", delegate { ToggleBar(); Account(); });
    }
    void Account()
    {
        if (mailBusy) return;
        if (accountOverlay != null && surface.Children.Contains(accountOverlay)) return;
        var panel = accountOverlay = Put(surface, new Grid { Background = B("#64000000") });
        var form = new StackPanel { Margin = new Thickness(34, 30, 34, 25) };
        Put(panel, new ScrollViewer { Content = form, Width = 498, HorizontalAlignment = HorizontalAlignment.Right, Background = Brushes.White, VerticalScrollBarVisibility = ScrollBarVisibility.Auto });
        Put(form, Label("Email account", 33, "#0072C6"));
        Put(form, Pad(Label("The live tile shows senders and subjects. Remove your account under Manual setup.", 15), 0, 10, 0, 10));
        Func<string, string, TextBox> field = (name, value) =>
        {
            Put(form, Pad(Label(name, 15, "#006AB3"), 0, 12));
            return Put(form, Edit(value ?? "", 17));
        };

        var provider = Put(form, new ComboBox { ItemsSource = new[] { "Manual setup", "Gmail", "Outlook.com", "Microsoft 365" }, SelectedItem = profile == null ? (Publisher(true) != null ? "Gmail" : Publisher(false) != null ? "Outlook.com" : "Manual setup") : (profile.Provider ?? "Manual setup"), FontSize = 19, Margin = new Thickness(0, 12, 0, 10) });
        var addressCaption = Put(form, Pad(Label("Email address", 15, "#006AB3"), 0, 12));
        var address = Put(form, Edit(profile?.Address ?? "", 17));
        var oauth = Put(form, new StackPanel());
        var hint = Put(oauth, Label("", 16, "#0072C6"));
        var id = Put(oauth, Edit(profile?.Provider == "Gmail" ? "" : profile?.ClientId ?? "", 17));
        var result = Put(oauth, Label("", 15, "#AA1731"));
        var buttons = Put(oauth, Row()); buttons.Background = accent;
        Command(buttons, "\uE77B", "Sign in", async delegate
        {
            if (mailBusy) return;
            mailBusy = true; form.IsEnabled = false; result.Text = "Sign in using your browser…";
            try
            {
                await ConnectProvider((string)provider.SelectedItem, address.IsVisible ? address.Text : "", id.Text);
                surface.Children.Remove(panel); ShowDraft(); mailBusy = false; ReceiveMail();
            }
            catch (OperationCanceledException) { mailBusy = false; result.Text = "Sign-in canceled."; }
            catch { mailBusy = false; addressCaption.Visibility = address.Visibility = Visibility.Visible; result.Text = "Enter your address and check permissions and IMAP settings."; }
            finally { form.IsEnabled = true; }
        });
        Command(buttons, "\uE711", "Cancel", delegate { surface.Children.Remove(panel); });
        int start = form.Children.Count;
        var user = field("Username (defaults to email address)", profile?.User);
        var input = field("Incoming server (IMAP / TLS 993)", profile?.Inbox);
        var output = field("Outgoing server (SMTP)", profile?.Outgoing);
        var port = Put(form, Pad(new CheckBox { Content = "STARTTLS on port 587 (off: TLS on 465)", IsChecked = profile?.Port == 587, FontSize = 15 }, 0, 15));
        Put(form, Pad(Label("Password or app password", 15, "#006AB3"), 0, 18));
        var pass = Put(form, new PasswordBox { FontSize = 20, Padding = new Thickness(6) });
        var info = Put(form, Pad(Label("", 14, "#AA1731"), 0, 10));
        var row = Put(form, Pad(Row(), 0, 13));
        row.Background = accent;
        Command(row, "\uE74E", "Apply", delegate
        {
            try
            {
                string sender = MailboxAddress.Parse(address.Text.Trim()).Address;
                if (pass.SecurePassword.Length == 0) throw new FormatException();
                var account = new Profile { Address = sender, User = string.IsNullOrWhiteSpace(user.Text) ? sender : user.Text.Trim(), Inbox = AccountHost(input), Outgoing = AccountHost(output), Port = port.IsChecked == true ? 587 : 465 };
                Commit(account);
                profile = account;
                if (sessionPassword != null) sessionPassword.Clear();
                sessionPassword = pass;
                form.Children.Remove(pass);
                surface.Children.Remove(panel); ShowDraft(); status.Text = "Account added. Choose Receive or Send.";
            }
            catch { info.Text = "Check your email address, server and password."; }
        });
        Command(row, "\uE711", "Cancel", delegate { pass.Clear(); surface.Children.Remove(panel); });
        Command(row, "\uE74D", "Remove account", delegate
        {
            if (MessageBox.Show(this, "Remove the account settings on this PC?", "Mail", MessageBoxButton.YesNo) != MessageBoxResult.Yes) return;
            try { Commit(null); } catch { info.Text = "Could not delete"; return; }
            pass.Clear();
            if (sessionPassword != null) sessionPassword.Clear();
            surface.Children.Remove(panel); ShowDraft(); status.Text = "Account removed";
        });
        Action select = delegate
        {
            bool manual = provider.SelectedIndex == 0, google = provider.SelectedIndex == 1;
            for (int n = start; n < form.Children.Count; n++) form.Children[n].Visibility = manual ? Visibility.Visible : Visibility.Collapsed;
            oauth.Visibility = manual ? Visibility.Collapsed : Visibility.Visible;
            bool bundled = !manual && Publisher(google) != null;
            addressCaption.Text = manual ? "Email address" : "Email address (optional)";
            address.Visibility = addressCaption.Visibility = bundled ? Visibility.Collapsed : Visibility.Visible;
            id.Visibility = google || bundled ? Visibility.Collapsed : Visibility.Visible;
            hint.Text = bundled ? "Select an account in your browser." : google ? "Select the Google desktop JSON file when signing in." : "Microsoft application (client) ID";
        };
        provider.SelectionChanged += delegate { select(); }; select();
        Animate(panel, 220, 0);
    }
    void ShowDraft()
    {
        if (inboxPanel != null) mailPage.Children.Remove(inboxPanel); inboxPanel = null;
        draftList.Visibility = Visibility.Visible; message.Focus();
    }
    bool CanConnect()
    {
        if (mailBusy) return false;
        if (profile == null || (profile.Provider == null && (sessionPassword == null || sessionPassword.SecurePassword.Length == 0))) { Account(); return false; }
        return true;
    }
    string MailError(Exception ex)
    {
        if (profile?.Provider != null && (ex is MailKit.Security.AuthenticationException || ex is Microsoft.Identity.Client.MsalException || ex is Google.Apis.Auth.OAuth2.Responses.TokenResponseException || ex is InvalidOperationException)) return "Sign in again in Settings and check IMAP and SMTP permissions.";
        if (ex is MailKit.Security.AuthenticationException) return "Sign-in failed. Check account settings and app password.";
        if (ex is SslHandshakeException) return "Secure connection failed. Check the server name and certificate.";
        if (ex is OperationCanceledException) return "Connection timed out.";
        return "Check your connection and account settings.";
    }
    async void SendMail()
    {
        if (!CanConnect()) return;
        MimeMessage mail;
        try { mail = Compose(profile.Address, to.Text, subject.Text, message.Text); }
        catch { status.Text = "Check the recipient address."; return; }
        if (MessageBox.Show(this, "From: " + profile.Address + "\nTo: " + string.Join(", ", mail.To.Mailboxes.Select(x => x.Address)) + "\nSubject: " + mail.Subject + "\n\nSend this message?", "Mail", MessageBoxButton.YesNo, MessageBoxImage.Question, MessageBoxResult.No) != MessageBoxResult.Yes) return;
        mailBusy = true; status.Text = "Sending…";
        bool submitting = false;
        try
        {
            using (var timeout = CancellationTokenSource.CreateLinkedTokenSource(closing.Token))
            using (var smtp = new SmtpClient())
            {
                timeout.CancelAfter(45000); var ct = timeout.Token;
                await smtp.ConnectAsync(profile.Outgoing, profile.Port, profile.Port == 587 ? SecureSocketOptions.StartTls : SecureSocketOptions.SslOnConnect, ct);
                await Login(smtp, ct);
                submitting = true;
                await smtp.SendAsync(mail, ct);
                status.Text = "Accepted by the outgoing server";
                try { await smtp.DisconnectAsync(true, ct); } catch { }
            }
        }
        catch (Exception e) { status.Text = submitting ? "Delivery status unknown. Check before sending again." : MailError(e); }
        finally { mailBusy = false; }
    }
    async Task ReadInbox(Func<IMailFolder, CancellationToken, Task> run)
    {
        if (!CanConnect()) return;
        mailBusy = true; status.Text = "Syncing…";
        try
        {
            using (var timeout = CancellationTokenSource.CreateLinkedTokenSource(closing.Token))
            using (var imap = new ImapClient())
            {
                timeout.CancelAfter(45000); var ct = timeout.Token;
                await imap.ConnectAsync(profile.Inbox, 993, SecureSocketOptions.SslOnConnect, ct);
                await Login(imap, ct);
                await imap.Inbox.OpenAsync(FolderAccess.ReadOnly, ct);
                await run(imap.Inbox, ct);
                try { await imap.DisconnectAsync(true, ct); } catch { }
            }
        }
        catch (Exception e) { status.Text = MailError(e); }
        finally { mailBusy = false; }
    }
    static async Task<IList<IMessageSummary>> Latest(IMailFolder folder, CancellationToken ct)
    {
        if (folder.Count == 0) return new List<IMessageSummary>();
        return await folder.FetchAsync(Math.Max(0, folder.Count - 30), -1, MessageSummaryItems.UniqueId | MessageSummaryItems.Envelope | MessageSummaryItems.Size | MessageSummaryItems.Flags, ct);
    }
    async void ReceiveMail()
    {
        await ReadInbox(async (folder, ct) =>
        {
            var items = await Latest(folder, ct);
            try { PublishTile(items); } catch (IOException) { }
            var validity = folder.UidValidity;
            ShowDraft(); draftList.Visibility = Visibility.Collapsed;
            var pane = inboxPanel = Put(mailPage, Layout("315 *", "*"), 1);
            Grid.SetColumnSpan(pane, 2); pane.Background = Brushes.White;
            var index = Put(pane, Layout("*", "115 *")); index.Background = B("#F1F1F1");
            Put(index, Pad(Label("Inbox", 33, "#0072C6"), 24));
            var entries = new StackPanel();
            Put(index, new ScrollViewer { Content = entries, VerticalScrollBarVisibility = ScrollBarVisibility.Auto }, 0, 1);
            var reader = Put(pane, Layout("*", "a a * 80"), 1); reader.Margin = new Thickness(36, 45, 34, 14);
            var title = Put(reader, Label(items.Count > 0 ? "Select a message" : "Your inbox is empty", 30, "#0072C6"));
            var sender = Put(reader, Pad(Label("", 16), 0, 14, 0, 12), 0, 1);
            var text = Put(reader, Edit("", 18, true), 0, 2); text.IsReadOnly = true;
            var tools = Put(reader, Row(), 0, 3);
            MimeMessage current = null;
            Command(tools, "\uE70F", "New", ShowDraft, "#0072C6");
            Command(tools, "\uE97A", "Reply", delegate
            {
                if (current == null) { status.Text = "Select a message"; return; }
                var reply = current.ReplyTo.Mailboxes.FirstOrDefault() ?? current.From.Mailboxes.FirstOrDefault();
                if (reply == null) { status.Text = "No reply address"; return; }
                if ((to.Text.Length + subject.Text.Length + message.Text.Length) > 0 && MessageBox.Show(this, "Replace the current text with a reply? Saved drafts will stay unchanged until you save.", "Mail", MessageBoxButton.YesNo, MessageBoxImage.Question, MessageBoxResult.No) != MessageBoxResult.Yes) return;
                to.Text = reply.Address; subject.Text = (current.Subject ?? "").StartsWith("Re:", StringComparison.OrdinalIgnoreCase) ? current.Subject : "Re: " + current.Subject;
                message.Clear(); ShowDraft();
            }, "#0072C6");
            Command(tools, "\uE72C", "Sync", ReceiveMail, "#0072C6");
            foreach (var summary in items.Reverse())
            {
                if (summary.Envelope == null || !summary.UniqueId.IsValid) continue;
                string name = summary.Envelope.From.ToString(), caption = summary.Envelope.Subject ?? "(No subject)";
                var card = new StackPanel { Margin = new Thickness(22, 12, 16, 13) };
                Put(card, Label(name, 16, "#434343")).MaxHeight = 26;
                Put(card, Label(caption, 18, summary.Flags?.HasFlag(MessageFlags.Seen) == true ? "#333333" : "#0072C6")).MaxHeight = 52;
                Put(card, Label(summary.Envelope.Date?.ToLocalTime().ToString("MM/dd HH:mm") ?? "", 13, "#666666"));
                Btn(entries, card, async delegate
                {
                    if (mailBusy) return;
                    current = null; title.Text = caption; sender.Text = name; text.Text = "";
                    if (!summary.Size.HasValue || summary.Size.Value > 12000000) { text.Text = "Message size is unknown or exceeds 12 MB."; return; }
                    await ReadInbox(async (inbox, token) =>
                    {
                        if (inbox.UidValidity != validity) { status.Text = "Sync again"; return; }
                        var received = await inbox.GetMessageAsync(summary.UniqueId, token);
                        current = received; text.Text = Plain(received); status.Text = "Read only"; Animate(reader, 38, 0);
                    });
                });
            }
            status.Text = "Latest " + items.Count + " messages   " + profile.Address; Animate(pane, 80, 0);
        });
    }
}

