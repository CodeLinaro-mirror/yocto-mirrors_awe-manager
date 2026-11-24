#!/bin/bash

# this script publishes a specific AWE-Manager release tag to our public repo
#
# Every release becomes one commit on top of the public main branch. The commit
# holds exactly the tree of the given tag, so untracked or modified files of the
# local working tree are never published.
#
# Usage: publish-tag.sh [--force] <tag>
#   --force  re-publish a tag that is already the latest public release
#            (replaces the tip of public main and moves the public tag)
#
# Configuration
REMOTE_NAME="public"

# how to dry-run the script against a local clone of the public repo (for testing):
# rm -rf ~/git-test/public-repo
# git clone --bare git@bitbucket.org:dspconcepts/awe-manager.git ~/git-test/public-repo
# PUBLISH_REMOTE_URL=$HOME/git-test/public-repo ./scripts/publish-tag.sh <tag>

REMOTE_URL="${PUBLISH_REMOTE_URL:-git@bitbucket.org:dspconcepts/awe-manager.git}"

TARGET_BRANCH="main"

FORCE=0
if [ "$1" = "--force" ]; then
    FORCE=1
    shift
fi
TAG_NAME=$1

if [ -z "$TAG_NAME" ]; then
    echo "❌ Error: Please provide a tag name."
    echo "Usage: $0 [--force] <tag>"
    exit 1
fi

# 1. Verification
if ! git rev-parse --verify --quiet "refs/tags/$TAG_NAME^{commit}" >/dev/null; then
    echo "❌ Error: Tag '$TAG_NAME' not found."
    exit 1
fi
TAG_TREE=$(git rev-parse "refs/tags/$TAG_NAME^{tree}")

# 2. Setup Remote (restored or removed again on exit)
PUB_REF="refs/publish/$TARGET_BRANCH"
EXPORT_REF="refs/publish/export"
OLD_LFS_URL=$(git config --get "remote.$REMOTE_NAME.lfsurl")
OLD_REMOTE_URL=""
if git remote | grep -qx "$REMOTE_NAME"; then
    OLD_REMOTE_URL=$(git remote get-url "$REMOTE_NAME")
    if [ "$OLD_REMOTE_URL" != "$REMOTE_URL" ]; then
        echo "🔄 Remote '$REMOTE_NAME' exists. Temporarily using URL: $REMOTE_URL"
        git remote set-url "$REMOTE_NAME" "$REMOTE_URL"
    fi
else
    echo "🔗 Adding temporary remote '$REMOTE_NAME': $REMOTE_URL"
    git remote add "$REMOTE_NAME" "$REMOTE_URL"
fi

cleanup() {
    git update-ref -d "$PUB_REF" 2>/dev/null
    git update-ref -d "$EXPORT_REF" 2>/dev/null
    if [ -z "$OLD_REMOTE_URL" ]; then
        git remote remove "$REMOTE_NAME"
        return
    fi
    if [ "$OLD_REMOTE_URL" != "$REMOTE_URL" ]; then
        git remote set-url "$REMOTE_NAME" "$OLD_REMOTE_URL"
    fi
    if [ -n "$OLD_LFS_URL" ]; then
        git config "remote.$REMOTE_NAME.lfsurl" "$OLD_LFS_URL"
    else
        git config --unset "remote.$REMOTE_NAME.lfsurl"
    fi
}
trap cleanup EXIT

# --- 💡 CRITICAL FIX FOR LOCAL WSL FOLDERS ---
# 1. Allow LFS to skip the "server" check
git config lfs.allowincompletepush true
# 2. Force LFS to use basic file copying for this specific remote
git config "remote.$REMOTE_NAME.lfsurl" "$REMOTE_URL"
# ---------------------------------------------

# 3. Inspect public repo
# public tags share their names with the internal tags but point to other
# commits, so tags are never fetched
PUB_TAG=$(git ls-remote --tags "$REMOTE_NAME" "refs/tags/$TAG_NAME" | cut -f1)
PUB_TIP=""
if git ls-remote --exit-code --heads "$REMOTE_NAME" "$TARGET_BRANCH" >/dev/null; then
    git fetch --quiet --no-tags "$REMOTE_NAME" "+refs/heads/$TARGET_BRANCH:$PUB_REF" || exit 1
    PUB_TIP=$(git rev-parse "$PUB_REF")
fi

PARENT="$PUB_TIP"
if [ -n "$PUB_TAG" ]; then
    if [ "$FORCE" -ne 1 ]; then
        echo "❌ Error: Tag '$TAG_NAME' is already published. Use --force to re-publish it."
        exit 1
    fi
    if [ "$PUB_TAG" != "$PUB_TIP" ]; then
        echo "❌ Error: Public tag '$TAG_NAME' is not the tip of $TARGET_BRANCH, re-publishing would rewrite later releases."
        exit 1
    fi
    PARENT=$(git rev-parse --verify --quiet "$PUB_TIP^")
fi

if [ -n "$PARENT" ] && [ "$(git rev-parse "$PARENT^{tree}")" = "$TAG_TREE" ]; then
    echo "❌ Error: '$TAG_NAME' has no changes compared to public $TARGET_BRANCH."
    exit 1
fi

# 4. Ensure LFS objects are present
echo "📦 Fetching LFS objects for $TAG_NAME..."
git lfs fetch origin "$TAG_NAME" || exit 1

# 5. Commit (exact tree of the tag on top of public main)
if [ -n "$PARENT" ]; then
    NEW_COMMIT=$(git commit-tree "$TAG_TREE" -p "$PARENT" -m "Public Release $TAG_NAME") || exit 1
else
    NEW_COMMIT=$(git commit-tree "$TAG_TREE" -m "Public Release $TAG_NAME") || exit 1
fi
git update-ref "$EXPORT_REF" "$NEW_COMMIT"

# 6. Push LFS Objects
echo "📤 Uploading LFS assets to $REMOTE_NAME..."
git lfs push "$REMOTE_NAME" "$EXPORT_REF" || exit 1

# 7. Push Code (branch and tag together or not at all)
echo "🚀 Pushing $TAG_NAME to $REMOTE_NAME/$TARGET_BRANCH..."
if [ -n "$PUB_TAG" ]; then
    PUSH_ARGS=(--force-with-lease="refs/heads/$TARGET_BRANCH:$PUB_TIP"
               "$NEW_COMMIT:refs/heads/$TARGET_BRANCH"
               "+$NEW_COMMIT:refs/tags/$TAG_NAME")
else
    PUSH_ARGS=("$NEW_COMMIT:refs/heads/$TARGET_BRANCH"
               "$NEW_COMMIT:refs/tags/$TAG_NAME")
fi
if git push --atomic "$REMOTE_NAME" "${PUSH_ARGS[@]}"; then
    echo "✅ Success! $TARGET_BRANCH is now at $NEW_COMMIT"
else
    echo "❌ Error: Push failed. Nothing was changed on $REMOTE_NAME."
    exit 1
fi
