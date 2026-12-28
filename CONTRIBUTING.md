# 贡献指南（如何上传与提交代码）

欢迎大家向本项目提交代码、修复 Bug 或补充文档！

## 方式一：通过 Fork + Pull Request 提交（所有人可用）

1. 点击本仓库右上角的 **Fork**，将仓库复制到你自己的 GitHub 账号下。
2. 在你 Fork 后的仓库中上传文件或修改代码：
   - **网页端直接上传**：点 `Add file` → `Upload files` 上传文件并提交。
   - **本地 Git 推送**：
     ```bash
     git clone https://github.com/<你的用户名>/student-management-system-2.git
     cd student-management-system-2
     # 修改或新增文件后
     git add .
     git commit -m "说明你的修改内容"
     git push origin main
     ```
3. 回到你的仓库页面，点击 **Contribute** → **Open pull request**，填写修改说明并提交。
4. 仓库维护者审核通过后点击 **Merge** 即可合并到主仓库。

## 方式二：成为协作者（Collaborator）直接上传

如果你是项目组成员，需要直接往本仓库上传文件或 `git push`，请联系仓库所有者将你的 GitHub 账号添加到 `Settings → Collaborators` 中。

## 问题反馈

如有问题或建议，欢迎在 [Issues](https://github.com/glowing-heart/student-management-system-2/issues) 中提出。
