using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using MailKit;
using MailKit.Net.Imap;
using MailKit.Net.Smtp;
using MailKit.Security;
using MimeKit;

partial class MetroApps
{
    // In-memory transport for MailKit. No sockets, saved credentials or external recipients.
    sealed class Transcript : Stream
    {
        readonly Queue<byte> response = new Queue<byte>();
        readonly StringBuilder partial = new StringBuilder();
        readonly bool imap;
        bool data;
        public string payload = "";
        public Transcript(bool incoming, string content = "")
        {
            imap = incoming; payload = content;
            Reply(imap ? "* PREAUTH [CAPABILITY IMAP4rev1] ready" : "220 mail.invalid ESMTP");
        }
        void Reply(string s) { foreach (var b in Encoding.ASCII.GetBytes(s + "\r\n")) response.Enqueue(b); }
        void Line(string line)
        {
            if (!imap)
            {
                if (data)
                {
                    if (line == ".") { data = false; Reply("250 accepted"); }
                    else payload += (line.StartsWith("..") ? line.Substring(1) : line) + "\r\n";
                }
                else if (line == "DATA") { data = true; Reply("354 send"); }
                else if (line == "QUIT") Reply("221 closing");
                else Reply("250 mail.invalid");
                return;
            }
            string tag = line.Split(' ')[0];
            string command = line.Substring(tag.Length + 1);
            if (command.StartsWith("LIST")) Reply(command.EndsWith("\"\"") ? "* LIST (\\Noselect) \"/\" \"\"" : "* LIST () \"/\" INBOX");
            else if (command.StartsWith("EXAMINE"))
            {
                Reply("* FLAGS (\\Seen)"); Reply("* 1 EXISTS"); Reply("* 0 RECENT"); Reply("* OK [UIDVALIDITY 17] valid");
                Reply(tag + " OK [READ-ONLY] examined"); return;
            }
            else if (command.Contains("BODY.PEEK[]"))
            {
                Reply("* 1 FETCH (UID 42 BODY[] {" + payload.Length + "}\r\n" + payload + ")");
            }
            else if (command.Contains("FETCH"))
            {
                Reply("* 1 FETCH (UID 42 FLAGS () RFC822.SIZE " + payload.Length + " ENVELOPE (NIL \"test\" ((NIL NIL \"from\" \"example.invalid\")) NIL NIL NIL NIL NIL NIL NIL))");
            }
            else if (command == "CAPABILITY") Reply("* CAPABILITY IMAP4rev1");
            else if (command == "LOGOUT") Reply("* BYE goodbye");
            else if (!command.StartsWith("LSUB")) throw new IOException(command);
            Reply(tag + " OK done");
        }
        public override int Read(byte[] bytes, int off, int count)
        {
            int n = 0; while (response.Count > 0 && n < count) bytes[off + n++] = response.Dequeue();
            return n;
        }
        public override void Write(byte[] bytes, int off, int count)
        {
            foreach (char ch in Encoding.ASCII.GetString(bytes, off, count))
            {
                if (ch == '\n') { Line(partial.ToString().TrimEnd('\r')); partial.Clear(); }
                else partial.Append(ch);
            }
        }
        public override bool CanRead => true;
        public override bool CanWrite => true;
        public override bool CanSeek => false;
        public override long Length => throw new NotSupportedException();
        public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
        public override long Seek(long a, SeekOrigin b) => throw new NotSupportedException();
        public override void SetLength(long n) => throw new NotSupportedException();
        public override void Flush() { }
    }
    static async Task<int> VerifyMail()
    {
        var p = new Profile { Provider = "Gmail", Address = "test@example.invalid", ClientId = "example.apps.googleusercontent.com", Key = Guid.NewGuid().ToString("N") };
        Endpoints(p);
        Protect(Cache(p) + ".client", Encoding.UTF8.GetBytes("sample"));
        await new TokenStore(Cache(p)).StoreAsync(p.Key, new Google.Apis.Auth.OAuth2.Responses.TokenResponse
        {
            AccessToken = "synthetic",
            ExpiresInSeconds = 3600,
            IssuedUtc = DateTime.UtcNow
        });
        if (await Access(p, false, CancellationToken.None) != "synthetic" || p.Port != 465) return 7;
        RemoveCache(p);
        p.Provider = "Outlook.com"; p.ClientId = Guid.NewGuid().ToString(); Endpoints(p);
        if (p.Outgoing != "smtp-mail.outlook.com" || p.Port != 587) return 8;
        try { await Access(p, false, CancellationToken.None); return 10; } catch (InvalidOperationException) { }
        Console.WriteLine("Google silent synthetic token, MSAL empty cache OK");
        var message = Compose("from@example.invalid", "to@example.invalid", Tr("Test", "動作確認"), Tr("Hello, Mail", "こんにちは、メール"));
        var sink = new Transcript(false);
        using (var smtp = new SmtpClient())
        {
            await smtp.ConnectAsync(sink, "mail.invalid", 25, SecureSocketOptions.None);
            await smtp.SendAsync(message); await smtp.DisconnectAsync(true);
        }
        Console.WriteLine("SMTP DATA OK " + sink.payload.Length);
        using (var imap = new ImapClient())
        {
            await imap.ConnectAsync(new Transcript(true, sink.payload), "mail.invalid", 143, SecureSocketOptions.None);
            await imap.Inbox.OpenAsync(FolderAccess.ReadOnly);
            var summary = await Latest(imap.Inbox, CancellationToken.None);
            if (summary.Count != 1 || summary[0].UniqueId.Id != 42) return 3;
            PublishTile(summary);
            if (!System.Text.Encoding.Unicode.GetString(Unlock(Local("mail-tile.bin"))).Contains("\t")) return 6;
            File.Copy(Local("mail-tile.bin"), "mail-sample.bin", true);
            Console.WriteLine("DPAPI mail tile OK");
            var received = await imap.Inbox.GetMessageAsync(summary[0].UniqueId);
            if (received.Subject != message.Subject || !Plain(received).Contains(Tr("Hello, Mail", "こんにちは、メール"))) return 4;
            Console.WriteLine("IMAP EXAMINE, FETCH, UID, MIME round trip OK");
            await imap.DisconnectAsync(true);
        }
        return 0;
    }
}
