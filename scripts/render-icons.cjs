// Renders the Ruby Lite icon sources from assets/ruby-lite-icon.svg.
// The workflow runs this before the Geode build so every package uses the same art.
const fs = require("fs");
const path = require("path");
const sharp = require("sharp");

(async () => {
  const root = path.resolve(__dirname, "..");
  const svg = fs.readFileSync(path.join(root, "assets", "ruby-lite-icon.svg"));
  const full = await sharp(svg, { density: 144 })
    .resize(1024, 1024, { fit: "fill" })
    .png()
    .toBuffer();

  const png = { palette: true, quality: 95, compressionLevel: 9, effort: 10 };
  await sharp(full)
    .resize(256, 256, { kernel: "lanczos3" })
    .png(png)
    .toFile(path.join(root, "resources", "ruby-icon.png"));
  await sharp(full)
    .resize(128, 128, { kernel: "lanczos3" })
    .png(png)
    .toFile(path.join(root, "logo.png"));

  console.log("Rendered resources/ruby-icon.png and logo.png");
})().catch((error) => {
  console.error(error);
  process.exit(1);
});
