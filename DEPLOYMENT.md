# Mesh Nexus custom domain

The production project lives on Nexus-GO / gh-pages. Keep the existing project URLs and anchors in service while preparing nexus.anubisdarkwatch.com. There is no active hostname override in this change.

1. Verify ownership of anubisdarkwatch.com in GitHub Pages and keep the verification TXT record. Check existing DNS records for nexus before changing anything. Leave www and the apex untouched.
2. For an independent landing address, use a separate Pages project for the domain with a landing redirect to https://anubisdarkwatch.github.io/Nexus-GO/nexus.html. This keeps the original Web Serial origin, bookmarks, browser preferences and firmware paths intact. A root redirect must preserve any legacy board fragment by routing those visitors to the original flasher.
3. Set the new project's custom domain to nexus.anubisdarkwatch.com in Settings → Pages before adding DNS. At the DNS provider create CNAME host nexus with target anubisdarkwatch.github.io. Do not include a path. Avoid a wildcard.
4. Wait for Pages to verify DNS and issue the certificate. Enforce HTTPS and check the landing page, flasher device hashes, ZIP files and guide links in a fresh browser. Keep this project on its current domain if verification fails.
5. For rollback remove the new DNS record before unbinding the domain. Keep domain verification in place.

[GitHub domain guidance](https://docs.github.com/en/pages/configuring-a-custom-domain-for-your-github-pages-site/managing-a-custom-domain-for-your-github-pages-site)
