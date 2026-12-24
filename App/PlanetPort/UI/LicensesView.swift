// PlanetPort - native iOS frontend for the Azahar 3DS emulator core.
// Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
//
// Third-party license list and license text viewer. The texts are the repository's own LICENSE and
// licenses/ files, bundled by App/project.yml.

import SwiftUI

/// One entry of licenses/components.json.
struct ThirdPartyComponent: Decodable, Identifiable {
    let name: String
    let version: String
    let license: String
    let role: String
    /// Copyright line or acknowledgment that must be shown (empty when the text already has it).
    let notice: String
    let url: String
    /// "LICENSE" or file names inside licenses/.
    let files: [String]

    var id: String { name }

    static func loadBundled() -> [ThirdPartyComponent] {
        guard let url = Bundle.main.url(forResource: "components", withExtension: "json", subdirectory: "licenses"),
              let data = try? Data(contentsOf: url) else { return [] }
        return (try? JSONDecoder().decode([ThirdPartyComponent].self, from: data)) ?? []
    }
}

struct ThirdPartyLicensesView: View {
    @State private var components: [ThirdPartyComponent] = []

    var body: some View {
        List(components) { component in
            NavigationLink {
                LicenseTextView(
                    title: component.name,
                    files: component.files,
                    notice: component.notice,
                    source: URL(string: component.url)
                )
            } label: {
                VStack(alignment: .leading, spacing: 2) {
                    Text(verbatim: component.name)
                        .font(.body.weight(.semibold))
                    Text(verbatim: "\(component.role) · \(component.version)")
                        .font(.caption)
                        .foregroundStyle(Color.secondary)
                    Text(verbatim: component.license)
                        .font(.caption)
                        .foregroundStyle(Color.secondary)
                }
            }
        }
        .listStyle(.insetGrouped)
        .navigationTitle("Licenze di terze parti")
        .navigationBarTitleDisplayMode(.inline)
        .onAppear {
            if components.isEmpty { components = ThirdPartyComponent.loadBundled() }
        }
    }
}

struct LicenseTextView: View {
    let title: String
    let files: [String]
    var notice = ""
    var source: URL?

    @State private var paragraphs: [String] = []

    var body: some View {
        ScrollView {
            // Lazy paragraphs: a single Text with a whole GPL is slow to lay out.
            LazyVStack(alignment: .leading, spacing: 10) {
                if let source {
                    Link("Sito del progetto", destination: source)
                }
                if !notice.isEmpty {
                    Text(verbatim: notice)
                        .font(.footnote.weight(.semibold))
                }
                ForEach(paragraphs.indices, id: \.self) { index in
                    Text(verbatim: paragraphs[index])
                        .font(.footnote)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .textSelection(.enabled)
            .padding()
        }
        .navigationTitle(title)
        .navigationBarTitleDisplayMode(.inline)
        .onAppear {
            if paragraphs.isEmpty { paragraphs = files.flatMap(Self.loadParagraphs) }
        }
    }

    private static func loadParagraphs(of file: String) -> [String] {
        let subdirectory = file == "LICENSE" ? nil : "licenses"
        guard let url = Bundle.main.url(forResource: file, withExtension: nil, subdirectory: subdirectory),
              let text = try? String(contentsOf: url, encoding: .utf8) else {
            return ["Testo non disponibile: \(file)"]
        }
        return text.components(separatedBy: "\n\n").filter {
            !$0.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
        }
    }
}
