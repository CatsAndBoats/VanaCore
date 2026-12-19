# One-Time Password key: setup

For Retail players whose PlayOnline login asks for a **One-Time Password** (the six digits from an authenticator app).

Give VanaCore App the authenticator's **setup key** once, and it makes the six digits for you at every login. You never
type a code again.

No One-Time Password on your account? You don't need any of this: leave the box empty.

## What the key is

When an authenticator app is added to a Square Enix account, Square Enix shows a QR code. Behind that QR code is a line
of letters and numbers, something like:

```
JBSW Y3DP EHPK 3PXP JBSW Y3DP EHPK 3PXP
```

That line is the **setup key**. Your authenticator app makes its six digits from it, and VanaCore can do the same. It
is not the six-digit code, and it is not your password.

## Step 1: get your key

### You already have it

Some apps keep the key and will show it to you: Bitwarden, 1Password, KeePass, Aegis, 2FAS and others (look for
"secret", "key" or "edit" on the Square Enix entry). Copy it and go to step 2.

Google Authenticator and Microsoft Authenticator won't show it. Use the next part.

### You don't have it

You need to take the authenticator off your account and add it again, this time writing the key down.

1. Log in to your [Square Enix account](https://secure.square-enix.com/account/app/svc/mypage).
2. Open **One-Time Password**.
3. **Remove** your current authenticator. You'll need a code from it, or your Emergency Removal Password.
4. Add a new one, and pick the **authenticator app** kind (the one for Google Authenticator or Microsoft
   Authenticator). Not the Square Enix Software Token, and not the key-ring token: those have no key to copy.
5. When the QR code shows, click **Unable to Scan QR Code**. The setup key appears as text.
6. **Copy the key** and keep it somewhere safe.
7. Add the same key to the authenticator app on your phone too (**Enter a setup key**), so your phone still works.
8. Type the six digits from your phone into the Square Enix page to finish.
9. Write down the new **Emergency Removal Password** Square Enix gives you.

## Step 2: give it to VanaCore App

1. Open VanaCore App and pick **Retail**.
2. Open **Profiles**, and edit your profile (or **Add Profile**).
3. Pick your **PlayOnline Slot**: the member you log in with.
4. Type that member's **Password**, if you haven't already.
5. Paste the key into **One-Time Password Key**. Spaces and lower-case letters are fine.
6. Click **Save**.

That's it. Press **START**: VanaCore types the password, makes the six digits and logs you in.

## Good to know

- **Where the key is kept:** in Windows Credential Manager, the same place as the slot's password. It is never written
  to a settings file, and it never leaves your PC.
- **The box looks empty when I come back:** a saved key shows as six dots. Leave it alone to keep it, or paste a new
  key over it.
- **To remove the key:** open Windows' **Credential Manager**, go to **Windows Credentials**, and remove
  `VanaCore/PlayOnline/slot 1/otp` (the number is your slot; `VanaCore/PlayOnline/EU/slot 1/otp` if you picked Europe
  as the profile's PlayOnline Region).
- **The code is refused:** check your PC's clock. The digits are made from the time, so a clock that is minutes out
  makes wrong ones. Windows Settings > Time & language > Date & time > **Sync now**.
- **The key isn't saved:** a key is only the letters A to Z and the digits 2 to 7. If yours has other characters, it
  was copied wrong.
- **No key saved for an account that has a One-Time Password:** VanaCore still types the password, then leaves the
  six digits to you.
- **Keep the key private.** Anyone with your password and this key can log in as you. Only save it on your own PC.
