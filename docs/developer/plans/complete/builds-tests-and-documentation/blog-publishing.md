# Document the blog publishing workflow

**Complete · 2026-12-16.** The agent instructions and developer guide
now describe how a draft becomes a published article.

## Original plan

Start at `4cf36ab` with the earlier agent and plan changes in the working
tree. Explain how to prepare and publish a post without changing articles,
the build or deployment.

1. Check how Pages handles drafts, the archive, the sidebar and deployment.
2. Document the steps in the developer guide and link them from `AGENTS.md`.
3. Verify the instructions against the build and CI rules. Check links,
   plan navigation and edit scope before and after archiving this plan.

## Findings

The site renders tracked drafts at direct URLs. The build generates the
blog sidebar from filenames, while the author maintains the archive.
Deployment depends on a push to `platformio`, so a local commit alone
doesn't change the live site.

## Outcome

The [publishing instructions](../../../build-docs.md#publish-a-blog-post)
cover draft visibility, moving and dating an article, updating links and
the archive, and automatic deployment. All 18
archive entries matched the blog filenames in descending order. The CI
planner selected a documentation build for both a draft edit and a move
to the blog. Only the push cases selected deployment. No article moved
and no live deployment ran.

Link, navigation, whitespace and scope checks passed before and after
archiving this plan.
