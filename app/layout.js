import "./globals.css";

export const metadata = {
  title: "All My Wavs",
  description: "My demos",
};

export default function RootLayout({ children }) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
