# Making the OmniCon database public

Goal: let any user connect to the `omnicon` database from any host, using the
app's existing password. Two things must be true:

1. **Network path open** — Oracle Cloud security list + the VM's own firewall
   must allow inbound TCP **13306** from the internet (`0.0.0.0/0`).
2. **Account granted for any host** — the MySQL account must exist as
   `'omnicon'@'%'` (accounts are `'user'@'host'` pairs).

> These steps run on the **DB server / Oracle Cloud Console**, not on a client
> device. A blocked client cannot grant itself access.

---

## Step 1 — Open the network in the Oracle Cloud Console

1. Open **Compute → Instances** and click the DB instance.
2. Under **Instance details → Primary VNIC**, click the **Subnet** link.
3. On the subnet page, click the **Security List** (or the **Network Security
   Group** if the instance uses one).
4. **Add Ingress Rule:**
   - **Stateless:** No
   - **Source Type:** CIDR
   - **Source CIDR:** `0.0.0.0/0`  ← this is what makes it public
   - **IP Protocol:** TCP
   - **Destination Port Range:** `13306`
   - **Description:** `OmniCon MySQL public`
5. Save.

> To restrict later, change the Source CIDR to specific IPs instead of
> `0.0.0.0/0`.

## Step 2 — Open the VM's own firewall

Connect to the instance (OCI **Cloud Shell** with `ssh`, or the instance's
**Console connection**), then:

```sh
# Ubuntu/Debian (ufw)
sudo ufw allow 13306/tcp

# OR Oracle Linux (firewalld)
sudo firewall-cmd --permanent --add-port=13306/tcp
sudo firewall-cmd --reload
```

## Step 3 — Make sure MariaDB listens on all interfaces

On the server, edit the MariaDB config (commonly
`/etc/mysql/mariadb.conf.d/50-server.cnf`) and set:

```
bind-address = 0.0.0.0
```

Then restart:

```sh
sudo systemctl restart mariadb
```

## Step 4 — Grant the account for any host (password-verified)

Copy this repo onto the server (or just the script), then run it. It prompts
for the app password, **verifies it by logging in first**, and only grants if
the password is correct:

```sh
./sql/grant_omnicon_remote.sh        # grants 'omnicon'@'%'
```

Or, if `ORACLE_APP_PASSWORD` is already set, provide it non-interactively:

```sh
OMNICON_DB_PASSWORD="$ORACLE_APP_PASSWORD" ./sql/grant_omnicon_remote.sh '%'
```

## Step 5 — Verify

From any client device:

```sh
mysql -h 147.224.62.87 -P 13306 -u omnicon -p omnicon -e 'SELECT 1;'
```

A successful `SELECT 1` confirms that this client can reach and authenticate to
the database. Then launch OmniCon normally.

If the password works on the server but a remote client reports error 2013,
check the client's network and security filters as well as the server logs.
Try another network; a reset during login does not necessarily mean the account
grant is missing.

---

### Security note

Opening to `0.0.0.0/0` means **anyone on the internet who has the password can
read and modify the database.** For a class project this is usually fine, but
use a strong password and consider restricting the Source CIDR in Step 1 once
you know which IPs need access.
These steps do not enable encrypted connections; use verified TLS or an SSH
tunnel on untrusted networks.
